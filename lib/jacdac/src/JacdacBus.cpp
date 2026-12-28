// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacBus.h"

#include <Arduino.h>
#include <SteamiPlatform.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "JacdacFrame.h"
#include "JacdacModule.h"

JacdacBus Jacdac;

#ifdef STEAMI_TARGET_HOST
__attribute__((weak)) void jacdacSerialLog(const char*) {}  // a test may define its own
#else
void jacdacSerialLog(const char* line) {
    if (Serial) {
        Serial.println(line);
    }
}
#endif

void jacdacHexId(const uint8_t id[JACDAC_ID_SIZE], char out[2 * JACDAC_ID_SIZE + 1]) {
    static const char digits[] = "0123456789abcdef";
    size_t at = 0;
    for (size_t i = 0; i < JACDAC_ID_SIZE; i++) {
        out[at++] = digits[id[i] >> 4];
        out[at++] = digits[id[i] & 0x0F];
    }
    out[at] = '\0';
}

bool jacdacAllFinite(std::initializer_list<float> values) {
    for (float v : values) {
        if (!isfinite(v)) {
            return false;
        }
    }
    return true;
}

namespace {
constexpr uint8_t BROADCAST_MARK = 0xAA;  // bytes 4-7 of a broadcast device id (jacdac-c)
constexpr size_t CLIENT_ANNOUNCE_CAP = JACDAC_HEADER_SIZE + 4 + 4;
constexpr size_t FRAME_CAP = JACDAC_HEADER_SIZE + 4 + JACDAC_MAX_SIZE;
}  // namespace

int JacdacDevice::index(uint32_t serviceClass) const {
    for (uint8_t i = 0; i < serviceCount; i++) {
        if (services[i] == serviceClass) {
            return i + 1;
        }
    }
    return -1;
}

void JacdacBus::attach(JacdacPort& port) {
    _port = &port;
    _started = false;
    _rxLen = 0;
    memset(_used, 0, sizeof(_used));
    _count = 0;
    memset(_subscriptions, 0, sizeof(_subscriptions));
    memset(_holders, 0, sizeof(_holders));
    memset(_kept, 0, sizeof(_kept));
    _wanted = false;
    _ackPending = false;
    _checked = millis();
    _restarts = 0;
    _attaches++;
}

void JacdacBus::start() {
    if (_port == nullptr) {
        JacdacPort* port = jacdacDefaultPort();
        if (port == nullptr) {
            return;
        }
        attach(*port);
    }
    const Guard guard(*this);
    _port->begin();
    broadcast(0, JACDAC_ANNOUNCE);  // the control service class is 0
    const uint32_t t0 = millis();
    _announced = t0 - JACDAC_ANNOUNCE_MS;  // the first client announce goes out now
    _started = true;
    while (millis() - t0 < JACDAC_DISCOVERY_MS) {
        announceIfDue();
        poll();
        delay(5);
    }
}

// -- sending

void JacdacBus::write(const uint8_t* frame, size_t n) {
    if (_port == nullptr) {
        return;
    }
    const Guard guard(*this);
    announceIfDue();  // a sketch that never leaves the bus free
    transmit(frame, n);
}

void JacdacBus::transmit(const uint8_t* frame, size_t n) {
    // Real modules restart when a frame of the board starts less than 1 ms after the end of
    // its previous one (bench of 2026-12-27). So: wait for the line to be free, then for 1 ms
    // since the last frame sent, then look again, a module may have started a frame meanwhile.
    // A limited number of times: a line that never rests must not hold the frame. Nothing is
    // waited after a frame of a module: on the kit B, a wait there (0.3 to 2 ms) made the
    // Haptic restart three times more than a frame sent at once.
    for (uint8_t k = 0; k < JACDAC_BUSY_TRIES; k++) {
        poll();
        if (_port->receiving()) {
            delayMicroseconds(JACDAC_BUSY_WAIT_US);
            continue;
        }
        const uint32_t since = micros() - _ended;
        if (since >= JACDAC_APART_US) {
            break;
        }
        delayMicroseconds(JACDAC_APART_US - since);
    }
    _port->send(frame, n);
    _ended = micros();
}

size_t JacdacBus::packClientAnnounce(uint8_t* frame, size_t cap) {
    if (_restarts < JACDAC_RESTARTS_MAX) {
        _restarts++;
    }
    uint8_t id[JACDAC_ID_SIZE];
    _port->boardId(id);
    const uint8_t payload[] = {_restarts, JACDAC_CLIENT_FLAGS, 1, 0};  // 1: packets sent
    return jacdacPackFrame(frame, cap, id, 0, JACDAC_CONTROL, JACDAC_ANNOUNCE, payload,
                           sizeof(payload));
}

void JacdacBus::announceIfDue() {
    if (!announceDue()) {
        return;
    }
    _announced = millis();
    uint8_t frame[CLIENT_ANNOUNCE_CAP];
    transmit(frame, packClientAnnounce(frame, sizeof(frame)));
}

void JacdacBus::keepAnnouncing() {
    if (_port == nullptr) {
        return;
    }
    const Guard guard(*this);
    announceIfDue();
}

void JacdacBus::announceFromIsr() {
    if (_busy || _wanted || _ackPending || !announceDue() || _port->receiving() ||
        micros() - _ended < JACDAC_APART_US) {  // too close to a frame of the board: next tick
        return;
    }
    _announced = millis();
    uint8_t frame[CLIENT_ANNOUNCE_CAP];
    _port->sendFromIsr(frame, packClientAnnounce(frame, sizeof(frame)));
    _ended = micros();
}

void JacdacBus::command(const JacdacDevice& d, uint8_t index, uint16_t command,
                        const uint8_t* payload, uint8_t len) {
    const Guard guard(*this);
    uint8_t frame[FRAME_CAP];
    const size_t n =
        jacdacPackFrame(frame, sizeof(frame), d.id, JACDAC_CMD_FLAG, index, command, payload, len);
    if (n) {
        write(frame, n);
    }
}

void JacdacBus::broadcast(uint32_t serviceClass, uint16_t command) {
    uint8_t id[JACDAC_ID_SIZE];
    for (uint8_t i = 0; i < 4; i++) {
        id[i] = static_cast<uint8_t>(serviceClass >> (8 * i));
        id[4 + i] = BROADCAST_MARK;
    }
    uint8_t frame[JACDAC_HEADER_SIZE + 4];
    const size_t n = jacdacPackFrame(frame, sizeof(frame), id, JACDAC_CMD_FLAG | JACDAC_CLASS_FLAG,
                                     JACDAC_BROADCAST, command, nullptr, 0);
    write(frame, n);
}

bool JacdacBus::wait(uint32_t timeoutMs, const volatile bool& done) {
    const uint32_t t0 = millis();
    while (millis() - t0 < timeoutMs) {
        poll();
        if (done) {
            return true;
        }
        delay(1);
    }
    return false;
}

uint8_t JacdacBus::rank(const uint8_t id[JACDAC_ID_SIZE]) const {
    const JacdacDevice* d = find(id);  // by its id: `d` may be a copy of the caller
    return d != nullptr ? static_cast<uint8_t>(d - _devices) : JACDAC_MAX_DEVICES;
}

JacdacBus::Kept* JacdacBus::kept(uint8_t device, uint16_t generation, uint8_t index, uint16_t reg) {
    for (Kept& k : _kept) {
        if (k.generation == generation && k.device == device && k.index == index && k.reg == reg) {
            return generation != 0 ? &k : nullptr;  // 0: free slots, no device has it
        }
    }
    return nullptr;
}

void JacdacBus::keep(uint8_t device, uint16_t generation, uint8_t index, uint16_t reg) {
    if (_replyLen > JACDAC_KEPT_SIZE) {
        return;  // asked again at each get
    }
    const uint32_t now = millis();
    Kept* slot = kept(device, generation, index, reg);
    if (slot == nullptr) {  // a free one, else the oldest one
        slot = &_kept[0];
        for (Kept& k : _kept) {
            if (k.generation == 0) {
                slot = &k;
                break;
            }
            if (now - k.at > now - slot->at) {
                slot = &k;
            }
        }
    }
    slot->at = now;
    slot->generation = generation;
    slot->reg = reg;
    slot->index = index;
    slot->len = _replyLen;
    slot->device = device;
    memcpy(slot->data, _reply, _replyLen);
}

bool JacdacBus::get(const JacdacDevice& d, uint8_t index, uint16_t reg, uint8_t* out,
                    uint8_t& len) {
    const Guard guard(*this);
    // `d` may move or go while waiting: only its id, generation and mute flag are used, read
    // first.
    uint8_t id[JACDAC_ID_SIZE];
    memcpy(id, d.id, sizeof(id));
    const uint16_t generation = d.generation;
    const uint8_t tries = d.mute ? 1 : JACDAC_RETRIES + 1;  // mute: probably unplugged
    const uint8_t device = rank(id);
    Kept* old = kept(device, generation, index, reg);
    if (old != nullptr) {
        if (millis() - old->at < JACDAC_KEEP_MS) {
            const uint8_t copied = old->len < len ? old->len : len;
            memcpy(out, old->data, copied);
            len = copied;
            return true;  // nothing on the line
        }
        old->generation = 0;  // freed: one turn of millis() later it would look young again
    }
    const uint16_t command = JACDAC_GET | reg;
    uint8_t frame[JACDAC_HEADER_SIZE + 4];
    const size_t n =
        jacdacPackFrame(frame, sizeof(frame), id, JACDAC_CMD_FLAG, index, command, nullptr, 0);
    memcpy(_wantedId, id, sizeof(id));
    _wantedIndex = index;
    _wantedCommand = command;
    _wanted = true;
    bool ok = false;
    // A frame left without answer whose start gap was stretched by an interrupt is not counted
    // as a try: real modules ignore it, so it tells nothing about the module. JACDAC_EXTRA_TRIES
    // times at most, for a mute module too. The port is asked right after the frame: an event
    // handler run by wait() may send another one.
    uint8_t extra = JACDAC_EXTRA_TRIES;
    for (uint8_t k = 0; k < tries && !ok; k++) {
        _replied = false;
        write(frame, n);
        const bool stretched = _port != nullptr && _port->stretched();
        ok = wait(JACDAC_TIMEOUT_MS, _replied);
        if (!ok && stretched && extra > 0) {
            extra--;
            k--;
        }
    }
    _wanted = false;
    if (!ok) {
        JacdacDevice* device = findMutable(id);
        if (device != nullptr) {
            device->mute = true;
        }
        return false;
    }
    // The slot is chosen only now: an event handler run by wait() may have read or written a
    // register, and filled or freed slots.
    keep(device, generation, index, reg);
    const uint8_t copied = _replyLen < len ? _replyLen : len;
    memcpy(out, _reply, copied);
    len = copied;
    return true;
}

bool JacdacBus::set(const JacdacDevice& d, uint8_t index, uint16_t reg, const uint8_t* payload,
                    uint8_t len, uint16_t kind) {
    const Guard guard(*this);
    uint8_t id[JACDAC_ID_SIZE];
    memcpy(id, d.id, sizeof(id));
    const uint16_t generation = d.generation;
    const uint8_t tries = d.mute ? 1 : JACDAC_RETRIES + 1;
    const uint8_t device = rank(id);
    uint8_t frame[FRAME_CAP];
    const size_t n = jacdacPackFrame(frame, sizeof(frame), id, JACDAC_CMD_FLAG | JACDAC_ACK_FLAG,
                                     index, kind | reg, payload, len);
    if (!n) {
        return false;
    }
    memcpy(_ackId, id, sizeof(id));
    _ackCrc = static_cast<uint16_t>(frame[0] | frame[1] << 8);
    _ackPending = true;
    bool ok = false;
    // As in get(): a stretched frame is not a try. For a register only: a command sent again
    // could run twice in a module that took the first frame and lost its acknowledgement.
    uint8_t extra = kind == JACDAC_SET ? JACDAC_EXTRA_TRIES : 0;
    for (uint8_t k = 0; k < tries && !ok; k++) {
        _acked = false;
        write(frame, n);
        const bool stretched = _port != nullptr && _port->stretched();
        ok = wait(JACDAC_TIMEOUT_MS, _acked);
        if (!ok && stretched && extra > 0) {
            extra--;
            k--;
        }
    }
    _ackPending = false;
    // The value changes, even without an acknowledgement (it may be the one that got lost).
    // Looked up after the wait: an event handler may have read the register meanwhile.
    Kept* old = kept(device, generation, index, reg);
    if (old != nullptr) {
        memset(old, 0, sizeof(*old));
    }
    if (!ok) {
        JacdacDevice* device = findMutable(id);
        if (device != nullptr) {
            device->mute = true;
        }
    }
    return ok;
}

// -- events

JacdacBus::Subscription* JacdacBus::findSubscription(const uint8_t id[JACDAC_ID_SIZE],
                                                     uint8_t index) {
    for (Subscription& s : _subscriptions) {
        if (s.used && s.index == index && memcmp(s.id, id, JACDAC_ID_SIZE) == 0) {
            return &s;
        }
    }
    return nullptr;
}

bool JacdacBus::subscribe(const uint8_t id[JACDAC_ID_SIZE], uint8_t index, JacdacHandler handler,
                          void* ctx) {
    Subscription* s = findSubscription(id, index);
    if (s == nullptr) {
        for (Subscription& free : _subscriptions) {
            if (!free.used) {
                s = &free;
                memset(s, 0, sizeof(*s));
                memcpy(s->id, id, JACDAC_ID_SIZE);
                s->index = index;
                break;
            }
        }
    }
    if (s == nullptr) {
        return false;
    }
    Listener* place = nullptr;
    for (Listener& l : s->listeners) {
        if (l.handler != nullptr && l.ctx == ctx) {
            place = &l;  // the same subscriber again
            break;
        }
        if (l.handler == nullptr && place == nullptr) {
            place = &l;
        }
    }
    if (place == nullptr) {
        return false;  // the service is heard already, so the slot is in use
    }
    place->ctx = ctx;  // before the handler: an interrupt calls no half-written listener
    place->handler = handler;
    s->used = true;
    return true;
}

void JacdacBus::unsubscribe(const uint8_t id[JACDAC_ID_SIZE], uint8_t index, const void* ctx) {
    Subscription* s = findSubscription(id, index);
    if (s == nullptr) {
        return;
    }
    bool heard = false;
    for (Listener& l : s->listeners) {
        if (l.handler != nullptr && l.ctx == ctx) {
            l.handler = nullptr;
        }
        heard = heard || l.handler != nullptr;
    }
    if (!heard) {
        s->used = false;  // the last one: the slot and its event counter are free
    }
}

// -- receiving

void JacdacBus::pollFromIsr() {
    if (_busy) {
        return;
    }
    poll();
}

void JacdacBus::poll() {
    if (_port == nullptr) {
        return;
    }
    Guard guard(*this);
    size_t got;
    do {  // a full buffer is scanned, then read again
        got = _port->read(_rx + _rxLen, sizeof(_rx) - _rxLen);
        if (got) {
            _rxLen += got;
            scan();
        }
    } while (got && _rxLen < sizeof(_rx));
    const uint32_t now = millis();
    if (now - _checked >= JACDAC_CHECK_MS) {  // after reading: fresh announces
        _checked = now;
        forget(now);
    }
}

void JacdacBus::scan() {
    const size_t n = _rxLen;
    size_t i = 0;
    long pending = -1;  // first place where a frame may still be arriving
    while (i + JACDAC_HEADER_SIZE <= n) {
        const int end = jacdacFrameEnd(_rx, i, n);
        if (end < 0) {
            const uint8_t size = _rx[i + 2];
            if (pending < 0 && size >= JACDAC_MIN_SIZE && size <= JACDAC_MAX_SIZE &&
                i + JACDAC_HEADER_SIZE + size > n) {
                pending = static_cast<long>(i);
            }
            i++;
            continue;
        }
        // The reserved flag: the frame may have another layout, it is dropped whole (jacdac-c).
        if (!(_rx[i + 3] & JACDAC_VNEXT_FLAG)) {
            _port->heard(_rx + i, static_cast<size_t>(end) - i);
            size_t pos = i + JACDAC_HEADER_SIZE;
            JacdacPacket p;
            while (jacdacNextPacket(_rx, i, end, pos, p)) {
                packet(p.flags, p.deviceId, p.serviceIndex, p.command, p.payload, p.len);
            }
        }
        i = static_cast<size_t>(end);
        pending = -1;  // a whole frame after it: that start was noise
    }
    if (pending >= 0) {
        i = static_cast<size_t>(pending);
    }
    if (n > JACDAC_KEEP && i < n - JACDAC_KEEP) {
        i = n - JACDAC_KEEP;
    }
    memmove(_rx, _rx + i, n - i);
    _rxLen = n - i;
}

void JacdacBus::packet(uint8_t flags, const uint8_t* id, uint8_t index, uint16_t command,
                       const uint8_t* payload, uint8_t len) {
    if (flags & (JACDAC_CMD_FLAG | JACDAC_CLASS_FLAG)) {
        // A command: the board's own echo, or between other devices. A service class in place
        // of the identifier: not a module, whatever the packet looks like.
        return;
    }
    index &= JACDAC_INDEX_MASK;  // as jacdac-ts reads it
    if (index == JACDAC_CONTROL && command == JACDAC_ANNOUNCE) {
        if (len > 4) {  // no service: another brain, or the board's own echo
            announce(id, payload, len);
        }
    } else if (index == JACDAC_ACK_INDEX) {
        if (_ackPending && command == _ackCrc && memcmp(id, _ackId, JACDAC_ID_SIZE) == 0) {
            _acked = true;
        }
    } else if (command & JACDAC_EVENT) {
        Subscription* s = findSubscription(id, index);
        const uint8_t counter = (command >> 8) & JACDAC_COUNTER_MASK;
        if (s == nullptr) {
            return;
        }
        const uint8_t ahead = (counter - s->counter) & JACDAC_COUNTER_MASK;
        // A late copy of the last event, even across the announce of a restart, which makes
        // the counter unknown: dropped.
        if (s->heard && counter == s->counter && (command & 0xFF) == s->code &&
            millis() - s->heardAt < JACDAC_COPIES_MS) {
            return;
        }
        // A repeat, or a late repeat of an older event (counter behind): dropped.
        if (!s->counterKnown || (ahead > 0 && ahead < JACDAC_COUNTER_WINDOW)) {
            s->counterKnown = true;
            s->counter = counter;
            s->heard = true;
            s->code = command & 0xFF;
            s->heardAt = millis();
            for (const Listener& l : s->listeners) {
                if (l.handler != nullptr) {
                    l.handler(l.ctx, command & 0xFF, payload, len);
                }
            }
        }
    } else if (_wanted && index == _wantedIndex && command == _wantedCommand &&
               memcmp(id, _wantedId, JACDAC_ID_SIZE) == 0) {
        // A frame holds 240 bytes at most (jacdacFrameEnd), so does a payload: never past _reply.
        if (len > sizeof(_reply)) {
            len = sizeof(_reply);
        }
        memcpy(_reply, payload, len);
        _replyLen = len;
        _replied = true;
    }
}

void JacdacBus::announce(const uint8_t* id, const uint8_t* payload, uint8_t len) {
    JacdacDevice* d = findMutable(id);
    const uint8_t restarts = payload[0] & 0x0F;
    if (d == nullptr || restarts < d->restarts) {  // new, or reset: configure again
        if (d == nullptr) {
            for (uint8_t k = 0; k < JACDAC_MAX_DEVICES; k++) {
                if (!_used[k]) {
                    _used[k] = true;
                    d = &_devices[k];
                    break;
                }
            }
            if (d == nullptr) {
                return;  // table full
            }
        }
        memset(d, 0, sizeof(*d));
        memcpy(d->id, id, JACDAC_ID_SIZE);
        if (++_generation == 0) {
            ++_generation;  // 0 is a free slot of the kept replies
        }
        d->generation = _generation;
        for (Subscription& s : _subscriptions) {
            if (s.used && memcmp(s.id, id, JACDAC_ID_SIZE) == 0) {
                s.counterKnown = false;  // its events are counted from 1 again
            }
        }
        sortDevices();
    }
    d->restarts = restarts;
    d->serviceCount = 0;
    for (uint8_t i = 4; i + 3 < len && d->serviceCount < JACDAC_MAX_SERVICES; i += 4) {
        d->services[d->serviceCount++] = payload[i] | payload[i + 1] << 8 | payload[i + 2] << 16 |
                                         static_cast<uint32_t>(payload[i + 3]) << 24;
    }
    d->seen = millis();
    d->mute = false;
}

void JacdacBus::forget(uint32_t now) {
    bool changed = false;
    for (uint8_t k = 0; k < JACDAC_MAX_DEVICES; k++) {
        if (_used[k] && now - _devices[k].seen > JACDAC_GONE_MS) {
            _used[k] = false;  // its holder keeps it: plugged back, it is its again
            changed = true;
        }
    }
    if (changed) {
        sortDevices();
    }
}

void JacdacBus::sortDevices() {
    _count = 0;
    for (uint8_t k = 0; k < JACDAC_MAX_DEVICES; k++) {
        if (!_used[k]) {
            continue;
        }
        size_t at = _count;
        while (at > 0 && memcmp(_devices[_order[at - 1]].id, _devices[k].id, JACDAC_ID_SIZE) > 0) {
            _order[at] = _order[at - 1];
            at--;
        }
        _order[at] = k;
        _count++;
    }
}

const JacdacDevice* JacdacBus::find(const uint8_t id[JACDAC_ID_SIZE]) const {
    for (uint8_t k = 0; k < JACDAC_MAX_DEVICES; k++) {
        if (_used[k] && memcmp(_devices[k].id, id, JACDAC_ID_SIZE) == 0) {
            return &_devices[k];
        }
    }
    return nullptr;
}

JacdacDevice* JacdacBus::findMutable(const uint8_t id[JACDAC_ID_SIZE]) {
    return const_cast<JacdacDevice*>(find(id));
}

// -- binding modules

// The device of the holder announces other services since a restart (another firmware): the
// holder is kept for its objects, as for a module unplugged, but holds that device no more.
bool JacdacBus::otherKind(const Holder& h) const {
    const JacdacDevice* d = h.user != nullptr ? find(h.id) : nullptr;
    return d != nullptr && !h.user->matches(*d);
}

JacdacBus::Holder* JacdacBus::holderOf(const uint8_t id[JACDAC_ID_SIZE]) {
    for (Holder& h : _holders) {
        if (h.used && memcmp(h.id, id, JACDAC_ID_SIZE) == 0 && !otherKind(h)) {
            return &h;
        }
    }
    return nullptr;
}

const JacdacBus::Holder* JacdacBus::holderOf(const uint8_t id[JACDAC_ID_SIZE]) const {
    return const_cast<JacdacBus*>(this)->holderOf(id);
}

JacdacBus::Holder* JacdacBus::holderFor(const JacdacModule& module) {
    for (Holder& h : _holders) {
        if (h.used && module.isKey(h.kind, h.number)) {
            return &h;
        }
    }
    return nullptr;
}

const JacdacDevice* JacdacBus::claim(JacdacModule& module) {
    if (module._bound) {
        const JacdacDevice* current = find(module._id);
        Holder* h = holderFor(module);
        const bool together = h == nullptr || memcmp(h->id, module._id, JACDAC_ID_SIZE) == 0;
        if (h != nullptr && together) {
            // Noted even when the device is of the kind no more: the object that was noted
            // may be gone, and otherKind() needs one to free the device.
            h->user = &module;
        }
        // Not when another object of the same number moved on: they stay together. Nor when
        // the device announces other services since a restart: not of the kind any more.
        if (current != nullptr && module.matches(*current) && together) {
            return current;
        }
    }
    const JacdacDevice* pick = nullptr;
    const JacdacDevice* firstFree = nullptr;
    int candidate = 0;
    for (size_t i = 0; i < _count; i++) {
        const JacdacDevice& d = device(i);
        if (!module.matches(d)) {
            continue;
        }
        const Holder* h = holderOf(d.id);
        if (h != nullptr && module.isKey(h->kind, h->number)) {
            pick = &d;  // its own module plugged back, or an object with the same number holds it
            break;
        }
        if (h == nullptr) {
            if (firstFree == nullptr) {
                firstFree = &d;
            }
            if (!module._bound && !module._boundOnce && candidate == module._number) {
                pick = &d;  // first binding: the n-th of the kind, if free
            }
        }
        candidate++;
    }
    // A lost object takes any free one; a new one too when its own is held, but nothing when
    // its number is past the modules of the kind.
    if (pick == nullptr && (module._boundOnce || module._number < candidate)) {
        pick = firstFree;
    }
    if (pick == nullptr) {
        return nullptr;
    }
    // One holder for a kind and a number: the one kept for an unplugged module moves with the
    // objects to the module taken instead, so the old module is free again.
    Holder* h = holderFor(module);
    for (size_t k = 0; h == nullptr && k < JACDAC_MAX_HOLDERS; k++) {
        if (!_holders[k].used) {
            h = &_holders[k];
            h->kind = module.kind();
            h->number = module._number;
            h->users = 0;
            h->used = true;
        }
    }
    if (h != nullptr) {
        memcpy(h->id, pick->id, JACDAC_ID_SIZE);
        h->user = &module;
        if (!module._holding && h->users < UINT8_MAX) {
            h->users++;
            module._holding = true;
        }
    }
    return pick;
}

void JacdacBus::release(JacdacModule& module) {
    // By kind and number, not by device id: the module may be unplugged.
    Holder* h = holderFor(module);
    if (h != nullptr) {
        if (module._holding && h->users > 0) {
            h->users--;
        }
        if (h->user == &module) {
            h->user = nullptr;  // until another of its objects, if any, looks for the module
        }
        if (h->users == 0) {  // also what hold() kept for an object that did not take it
            h->used = false;
        }
    }
    module._holding = false;
}

size_t JacdacBus::ignored(const JacdacModule& module) const {
    size_t n = 0;
    for (size_t i = 0; i < _count; i++) {
        if (module.matches(device(i)) && holderOf(device(i).id) == nullptr) {
            n++;
        }
    }
    return n;
}

void JacdacBus::say(const char* who, const char* detail, const char* code) {
    if (_silent) {
        return;
    }
    char line[128];
    snprintf(line, sizeof(line), "[STeaMi] %s: %s (%s)", who, detail, code);
    this->log(line);
}

bool JacdacBus::counter(const uint8_t id[JACDAC_ID_SIZE], uint8_t index, uint8_t& value) {
    const Subscription* s = findSubscription(id, index);
    if (s == nullptr || !s->counterKnown) {
        return false;
    }
    value = s->counter;
    return true;
}

void JacdacBus::setCounter(const uint8_t id[JACDAC_ID_SIZE], uint8_t index, uint8_t value) {
    Subscription* s = findSubscription(id, index);
    if (s != nullptr) {
        s->counterKnown = true;
        s->counter = value;
    }
}

bool JacdacBus::held(const uint8_t id[JACDAC_ID_SIZE]) const {
    return holderOf(id) != nullptr;
}

bool JacdacBus::hold(const uint8_t id[JACDAC_ID_SIZE], const char* kind, int number) {
    Holder* h = holderOf(id);
    for (size_t k = 0; h == nullptr && k < JACDAC_MAX_HOLDERS; k++) {
        if (!_holders[k].used) {
            h = &_holders[k];
        }
    }
    if (h == nullptr) {
        return false;
    }
    if (!h->used) {
        h->users = 0;  // the bind() of the object counts it, not this
    }
    memcpy(h->id, id, JACDAC_ID_SIZE);
    h->kind = kind;
    h->number = number;
    h->used = true;
    h->user = nullptr;  // the bind() of the object notes it
    return true;
}

size_t JacdacBus::subscriptionCount() const {
    size_t n = 0;
    for (const Subscription& s : _subscriptions) {
        n += s.used ? 1 : 0;
    }
    return n;
}
