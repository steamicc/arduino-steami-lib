// SPDX-License-Identifier: GPL-3.0-or-later

// The Arduino IDE compiles every source of the library for every sketch, and links STM32duinoBLE
// into each sketch where one of them includes it (about 40 KB of flash and 2 KB of RAM). Behind
// __has_include, this file includes it only when the sketch brought the library in, by including
// SteamiRadio.h: otherwise it compiles to nothing.
#include <SteamiTarget.h>
#if defined(STEAMI_TARGET_CODAL) || __has_include(<STM32duinoBLE.h>)

#include <SteamiPlatform.h>
#include <SteamiTime.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "SteamiRadio.h"

#ifdef STEAMI_TARGET_CODAL
using namespace steami_ble;  // the names of STM32duinoBLE
#endif

namespace {

// Advertising data types.
constexpr uint8_t AD_SHORT_NAME = 0x08;
constexpr uint8_t AD_NAME = 0x09;
constexpr uint8_t AD_MANUFACTURER = 0xFF;

// A text in the manufacturer data: STX, then the text in UTF-8, padded with NUL to 3 bytes at
// least (1 and 2 bytes are the int8 and int16 frames).
constexpr uint8_t TEXT_MARKER = 0x02;
constexpr int TEXT_MIN = 3;

// Advertising and listening in turn: each turn lasts TURN_MS plus 0 to 255 ms.
constexpr uint32_t TURN_MS = 100;
// Listening alone: scans chained, LISTEN_MS plus 0 to 127 ms each.
constexpr uint32_t LISTEN_MS = 300;
constexpr uint32_t RETRY_MS = 50;  // a start the stack refused is tried again after this

// The kit's messages (steami_radio_msg), as steami.Radio of MicroPython: a message goes out as
// numbered frames, each held MSG_HOLD_MS (less and nothing gets through), MSG_ROUNDS times over.
constexpr uint32_t MSG_HOLD_MS = 200;
constexpr uint8_t MSG_ROUNDS = 3;
constexpr uint16_t MSG_INTERVAL_UNITS = 48;   // 30 ms in steps of 0.625 ms
constexpr uint32_t MSG_QUIET_MS = 300;        // silence of the other boards required before a send
constexpr uint32_t MSG_WAIT_MAX_MS = 3000;    // the wait for it ends there: the send goes anyway
constexpr uint32_t MSG_WAIT_STEP_MS = 5;      // the wait polls the radio this often
constexpr uint32_t MSG_LISTEN_MAX_MS = 3600;  // listening without a break: the longest message
constexpr uint32_t RX_SHOW_MS = 500;          // the icon of a received message stays this long

constexpr int KIND_NONE = 0;
constexpr int KIND_INTEGER = 1;
constexpr int KIND_TEXT = 2;

bool validUtf8(const uint8_t* s, int n) {
    int i = 0;
    while (i < n) {
        const uint8_t c = s[i];
        int extra;
        uint32_t cp;
        if (c < 0x80) {
            i++;
            continue;
        }
        if ((c & 0xE0) == 0xC0) {
            extra = 1;
            cp = c & 0x1F;
        } else if ((c & 0xF0) == 0xE0) {
            extra = 2;
            cp = c & 0x0F;
        } else if ((c & 0xF8) == 0xF0) {
            extra = 3;
            cp = c & 0x07;
        } else {
            return false;
        }
        if (i + extra >= n) {
            return false;
        }
        for (int k = 1; k <= extra; k++) {
            if ((s[i + k] & 0xC0) != 0x80) {
                return false;
            }
            cp = (cp << 6) | (s[i + k] & 0x3F);
        }
        const uint32_t least = extra == 1 ? 0x80 : extra == 2 ? 0x800 : 0x10000;
        if (cp < least || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
            return false;
        }
        i += 1 + extra;
    }
    return true;
}

bool matches(const char* name, const char* deviceName, bool named, const char* address) {
    return (named && strcmp(name, deviceName) == 0) || strcmp(name, address) == 0;
}

}  // namespace

SteamiRadio* SteamiRadio::_active = nullptr;
bool SteamiRadio::_bleStarted = false;
uint32_t SteamiRadio::_seed = 0;
SteamiRadio::StoredDraws SteamiRadio::_draws = {drawJitter, drawTurn, drawMsgid};

// ----------------------------------------------------------------------------
// Frames
// ----------------------------------------------------------------------------

namespace steami_radio {

int buildFrame(uint8_t* out, const char* name, int kind, long long value, uint8_t size,
               const char* text) {
    const size_t nameLength = strlen(name);
    if (nameLength + 2 > SteamiRadio::FRAME_MAX) {
        return 0;
    }
    uint8_t data[SteamiRadio::FRAME_MAX];
    size_t dataLength = 0;
    if (kind == KIND_INTEGER) {
        if (size == 1) {
            if (value < -128 || value > 127) {
                return 0;
            }
            data[0] = static_cast<uint8_t>(value & 0xFF);
            dataLength = 1;
        } else if (size == 2) {
            if (value < -32768 || value > 32767) {
                return 0;
            }
            data[0] = static_cast<uint8_t>(value & 0xFF);
            data[1] = static_cast<uint8_t>((value >> 8) & 0xFF);
            dataLength = 2;
        } else {
            return 0;
        }
    } else if (kind == KIND_TEXT) {
        const size_t textLength = text == nullptr ? 0 : strlen(text);
        if (textLength + 1 > sizeof(data)) {
            return 0;
        }
        data[0] = TEXT_MARKER;
        if (textLength > 0) {
            memcpy(data + 1, text, textLength);
        }
        dataLength = textLength + 1;
        while (dataLength < static_cast<size_t>(TEXT_MIN)) {
            data[dataLength++] = 0;
        }
    }
    const size_t total = nameLength + 2 + (kind == KIND_NONE ? 0 : dataLength + 2);
    if (total > SteamiRadio::FRAME_MAX) {
        return 0;
    }
    size_t i = 0;
    out[i++] = static_cast<uint8_t>(nameLength + 1);
    out[i++] = AD_NAME;
    for (size_t k = 0; k < nameLength; k++) {
        out[i++] = static_cast<uint8_t>(name[k]);
    }
    if (kind != KIND_NONE) {
        out[i++] = static_cast<uint8_t>(dataLength + 1);
        out[i++] = AD_MANUFACTURER;
        memcpy(out + i, data, dataLength);
        i += dataLength;
    }
    return static_cast<int>(i);
}

void parseFields(const uint8_t* adv, int length, char* name, size_t nameSize, bool& hasName,
                 const uint8_t*& data, int& dataLength) {
    hasName = false;
    name[0] = '\0';
    data = nullptr;
    dataLength = -1;
    int i = 0;
    while (i + 1 < length) {
        const int n = adv[i];
        if (n == 0) {
            break;
        }
        const uint8_t kind = adv[i + 1];
        int end = i + 1 + n;
        if (end > length) {
            end = length;
        }
        const int fieldLength = end - (i + 2);
        if (kind == AD_NAME || kind == AD_SHORT_NAME) {
            // As MicroPython: a name that is not UTF-8 is no name; the last name field counts. An
            // empty name is reported (hasName, name "") and leaves the device unnamed.
            if (validUtf8(adv + i + 2, fieldLength) &&
                static_cast<size_t>(fieldLength) < nameSize) {
                memcpy(name, adv + i + 2, fieldLength);
                name[fieldLength] = '\0';
                hasName = true;
            } else {
                name[0] = '\0';
                hasName = false;
            }
        } else if (kind == AD_MANUFACTURER && data == nullptr) {
            data = adv + i + 2;
            dataLength = fieldLength;
        }
        i += 1 + n;
    }
}

bool decodeInteger(const uint8_t* data, int length, int& value) {
    if (length == 1) {
        value = data[0] > 127 ? data[0] - 256 : data[0];
        return true;
    }
    if (length == 2) {
        value = static_cast<int16_t>(static_cast<uint16_t>(data[0] | (data[1] << 8)));
        return true;
    }
    return false;
}

void nameFromUid(const uint8_t* uid, char* out, size_t size) {
    const unsigned a = uid[2];
    const unsigned b = ((static_cast<unsigned>(uid[0]) << 2) | 2u) & 0xFFu;
    snprintf(out, size, "STeaMi-%02X%02X", a, b);
}

bool decodeText(const uint8_t* data, int length, char* text, size_t textSize) {
    if (length < TEXT_MIN || data[0] != TEXT_MARKER) {
        return false;
    }
    int n = length - 1;
    while (n > 0 && data[n] == 0) {  // rstrip(b"\x00") of data[1:]
        n--;
    }
    if (!validUtf8(data + 1, n) || static_cast<size_t>(n) >= textSize) {
        return false;
    }
    memcpy(text, data + 1, n);
    text[n] = '\0';
    return true;
}

}  // namespace steami_radio

// ----------------------------------------------------------------------------
// Start
// ----------------------------------------------------------------------------

bool SteamiRadio::begin() {
    if (_status != SteamiStatus::NOT_STARTED) {
        return _status == SteamiStatus::OK;
    }
    if (!_bleStarted) {
        if (BLE.begin() == 0) {
            _status = SteamiStatus::NOT_RESPONDING;
            _board->report("SteamiRadio", _status,
                           "the BLE radio of the STM32WB55 did not start. Install the BLE HCI "
                           "Layer wireless stack: "
                           "https://wiki.steami.cc/docs/software/preparer/pile-radio",
                           STEAMI_E_NOT_ANSWERING);
            return false;
        }
        _bleStarted = true;
    }
    const SteamiString address = BLE.address();
    snprintf(_address, sizeof(_address), "%s", address.c_str());
    for (char* c = _address; *c != '\0'; c++) {
        *c = static_cast<char>(tolower(static_cast<unsigned char>(*c)));
    }
    for (const char* c = _address; *c != '\0'; c++) {
        _seed = _seed * 31 + static_cast<uint8_t>(*c);
    }
    _seed ^= steamiMillis();
    if (_seed == 0) {
        _seed = 0x5EA7u;
    }
    // The name comes from the unique ID of the chip, as in MicroPython, not from the random
    // address STM32duinoBLE draws at each start.
    uint8_t uid[STEAMI_UNIQUE_ID_SIZE];
    steamiUniqueId(uid);
    steami_radio::nameFromUid(uid, _name, sizeof(_name));
    // The sender of the messages is the four hex digits of the name, "STeaMi-XXXX".
    _sender = static_cast<uint16_t>(strtoul(_name + 7, nullptr, 16));
    if (!_msgidReady) {
        // A board that restarts rarely repeats its last number: the start is random.
        _msgid = _draws.msgid();
        _msgidReady = true;
    }
    _active = this;
    BLE.setEventHandler(BLEDiscovered, onDiscovered);
    _status = SteamiStatus::OK;
    return true;
}

const char* SteamiRadio::error() const {
    switch (_status) {
        case SteamiStatus::OK:
            return "";
        case SteamiStatus::NOT_STARTED:
            return "not started";
        default:
            return "no answer";
    }
}

SteamiString SteamiRadio::name() {
    if (!begin()) {
        return SteamiString("");
    }
    return SteamiString(_name);
}

// ----------------------------------------------------------------------------
// Sending
// ----------------------------------------------------------------------------

bool SteamiRadio::advertiseFrame(const char* name, Kind kind, long long value, uint8_t size,
                                 const char* text) {
    if (!begin() || _sniffing) {
        return false;
    }
    update();
    uint8_t frame[FRAME_MAX];
    const int length = steami_radio::buildFrame(frame, name == nullptr ? _name : name,
                                                static_cast<int>(kind), value, size, text);
    if (length == 0) {
        return false;
    }
    if (length == _frameLength && memcmp(frame, _frame, length) == 0) {
        return true;
    }
    memcpy(_frame, frame, length);
    _frameLength = static_cast<uint8_t>(length);
    if (_phase == Phase::ADVERTISING) {
        // Change the frame in place; the phase keeps its end.
        if (!advertiseNow()) {
            _phase = Phase::IDLE;
            arm(RETRY_MS);
        }
    } else if (_phase == Phase::IDLE) {
        start();
    }
    // Listening: the next advertising phase sends it.
    return true;
}

bool SteamiRadio::setInterval(uint32_t ms) {
    if (ms < INTERVAL_MIN_MS || ms > INTERVAL_MAX_MS) {
        return false;
    }
    _intervalMs = static_cast<uint16_t>(ms);
    if (_phase == Phase::ADVERTISING && !advertiseNow()) {
        _phase = Phase::IDLE;
        arm(RETRY_MS);
    }
    return true;
}

void SteamiRadio::stopAdvertising() {
    _frameLength = 0;
    if (_phase == Phase::ADVERTISING) {
        _armed = false;
        quiet();
        start();
    } else if (_phase == Phase::IDLE) {
        _armed = false;  // a start the stack refused: nothing to advertise any more
        start();
    }
}

// ----------------------------------------------------------------------------
// The kit's messages
// ----------------------------------------------------------------------------

bool SteamiRadio::post(uint8_t kind, const char* name, const steami_radio_msg::Value& value) {
    namespace msg = steami_radio_msg;
    uint8_t body[msg::MAX_BODY];
    size_t length = 0;
    if (!msg::bodyOf(kind, name, value, body, length)) {
        return false;  // too long, or not UTF-8: nothing is sent
    }
    if (!begin() || _sniffing) {
        return false;
    }
    const SteamiLock::Guard guard(_busy);
    autoListen();
    const uint8_t msgid = _msgid++;
    waitQuiet();
    uint8_t frames[msg::MAX_FRAMES][msg::FRAME_MAX];
    uint8_t lens[msg::MAX_FRAMES];
    const uint8_t count = msg::encode(_group, _sender, msgid, kind, body, length, frames, lens);
    return count > 0 && transmit(count, frames, lens);
}

void SteamiRadio::waitQuiet() {
    // Listen before talking: a board hears nothing while it sends, so wait until no other board
    // has sent a message frame for MSG_QUIET_MS (at most MSG_WAIT_MAX_MS). The radio keeps
    // listening meanwhile.
    const uint32_t start = steamiMillis();
    while (steamiMillis() - start < MSG_WAIT_MAX_MS) {
        update();
        if (_listenSinceSet) {
            // listening has just started: listen for the quiet time at least
            if (steamiMillis() - _listenSince < MSG_QUIET_MS) {
                steamiSleepMs(MSG_WAIT_STEP_MS);
                continue;
            }
            _listenSinceSet = false;
        }
        if (!_haveLastMessage) {
            return;
        }
        const uint32_t since = steamiMillis() - _lastMessage;
        if (since >= MSG_QUIET_MS) {
            _haveLastMessage = false;  // and the stamp never comes round again
            return;
        }
        const uint32_t left = MSG_QUIET_MS - since;
        steamiSleepMs(left < MSG_WAIT_STEP_MS ? left : MSG_WAIT_STEP_MS);
    }
}

bool SteamiRadio::transmit(uint8_t count, uint8_t frames[][steami_radio_msg::FRAME_MAX],
                           const uint8_t* lens) {
    // Pause the background like scan() does, advertise each frame for MSG_HOLD_MS, MSG_ROUNDS
    // times over, then give the hand back.
    _hold = true;
    _rxPending = false;
    _rxClearing = false;
    _rxShown = false;
    if (_draw != nullptr) {
        _draw(_screen, true);
    }
    halt();
    BLE.poll();
    const uint32_t deafSince = steamiMillis();
    BLE.setConnectable(false);
    BLE.setAdvertisingInterval(MSG_INTERVAL_UNITS);
    uint8_t taken = 0;  // bit i: the stack took the frame i at least once
    for (uint8_t round = 0; round < MSG_ROUNDS; round++) {
        for (uint8_t i = 0; i < count; i++) {
            _messageFrame[0] = static_cast<uint8_t>(lens[i] + 1);  // AD length: type and data
            _messageFrame[1] = AD_MANUFACTURER;
            memcpy(_messageFrame + 2, frames[i], lens[i]);
            _advertisingData.setRawData(_messageFrame, lens[i] + 2);
            BLE.setAdvertisingData(_advertisingData);
            if (BLE.advertise() == 1) {
                taken = static_cast<uint8_t>(taken | (1u << i));
            }  // else the stack refused this one: the next rounds repeat it
            const uint32_t held = steamiMillis();
            while (steamiMillis() - held < MSG_HOLD_MS) {
                BLE.poll();
                steamiSleepMs(1);
            }
        }
    }
    BLE.stopAdvertise();
    // Nothing was heard meanwhile: this time does not make the others older.
    const uint32_t deaf = steamiMillis() - deafSince;
    for (Device& d : _table) {
        if (static_cast<int32_t>(deafSince - d.ticks) >= 0) {  // not a late frame of the scan
            d.ticks += deaf;
        }
    }
    _hold = false;
    start();
    if (_clear != nullptr) {
        _clear(_screen);
    }
    return taken == static_cast<uint8_t>((1u << count) - 1u);
}

void SteamiRadio::autoListen() {
    // The message calls listen by themselves (as radio.on() of the micro:bit), unless the sketch
    // turned listening off on purpose.
    if (!_listening && !_listenOff) {
        listen(true);
        if (_listening) {
            // Nothing heard yet means nothing, not a quiet air: waitQuiet() makes the first
            // message listen for the quiet time at least.
            _listenSince = steamiMillis();
            _listenSinceSet = true;
        }
    }
}

bool SteamiRadio::receive(SteamiRadioMessage& m) {
    autoListen();
    update();
    if (_queueCount == 0) {
        return false;
    }
    m = _queue[_queueHead];
    _queue[_queueHead] = SteamiRadioMessage();
    _queueHead = static_cast<uint8_t>((_queueHead + 1) % QUEUE_SIZE);
    _queueCount--;
    return true;
}

void SteamiRadio::sniff(bool on) {
    if (!begin()) {
        return;
    }
    update();
    if (on == _sniffing) {
        return;
    }
    _sniffing = on;
    if (on) {
        _frameHead = 0;
        _frameCount = 0;
        if (_phase == Phase::ADVERTISING) {
            _armed = false;
            quiet();
            start();
        } else if (_phase == Phase::IDLE) {
            _armed = false;
            start();
        }
    } else if (_phase == Phase::IDLE) {
        _armed = false;
        start();
    }
}

bool SteamiRadio::receiveFrame(SteamiRadioFrame& frame) {
    update();
    if (_frameCount == 0) {
        return false;
    }
    frame = _frameQueue[_frameHead];
    _frameHead = static_cast<uint8_t>((_frameHead + 1) % FRAME_QUEUE_SIZE);
    _frameCount--;
    return true;
}

void SteamiRadio::heardMessage(const uint8_t* data, int length, uint32_t now) {
    // A frame of a message: queue the message once it is complete. The other groups are left out
    // first: they would fill the few slots of the reassembler.
    namespace msg = steami_radio_msg;
    msg::Message done;
    if (data[1] != _group || !_reassembler.feed(data, static_cast<size_t>(length), now, done)) {
        return;
    }
    msg::ParsedBody parsed;
    if (!msg::parseBody(done.kind, done.body, done.len, parsed)) {
        return;
    }
    SteamiRadioMessage m;
    m.kind = done.kind;
    // The value: the text of a string or a text, else what follows the name and its NUL ("42",
    // "3.5"). It goes through a buffer: the body is not NUL-terminated.
    const bool isText = done.kind == msg::KIND_STRING || done.kind == msg::KIND_TEXT;
    const uint8_t* value = isText ? parsed.text : done.body + parsed.nameLen + 1;
    const size_t valueLength = isText ? parsed.textLen : done.len - parsed.nameLen - 1;
    char buffer[msg::MAX_BODY + 1];
    memcpy(buffer, value, valueLength);
    buffer[valueLength] = '\0';
    m.value = SteamiString(buffer);
    if (done.kind != msg::KIND_STRING) {
        m.name = SteamiString(parsed.name);
    }
    char sender[5];
    snprintf(sender, sizeof(sender), "%04X", static_cast<unsigned>(done.sender));
    m.sender = SteamiString(sender);
    if (_queueCount == QUEUE_SIZE) {  // the oldest is lost
        _queueHead = static_cast<uint8_t>((_queueHead + 1) % QUEUE_SIZE);
        _queueCount--;
    }
    _queue[(_queueHead + _queueCount) % QUEUE_SIZE] = m;
    _queueCount++;
    if (_screen != nullptr) {
        _rxPending = true;  // not drawn from the BLE callback: update() does it
        _rxClearing = false;
    }
}

// ----------------------------------------------------------------------------
// Activity icons
// ----------------------------------------------------------------------------

void SteamiRadio::setActivity(SteamiDisplay* screen, void (*draw)(void*, bool),
                              void (*clear)(void*)) {
    _rxPending = false;
    _rxClearing = false;
    rxClearNow();  // an icon still shown goes from the old screen
    _screen = screen;
    _draw = screen == nullptr ? nullptr : draw;
    _clear = screen == nullptr ? nullptr : clear;
}

void SteamiRadio::serveActivity() {
    // The received icon is drawn at the first update() after the message, and cleared
    // RX_SHOW_MS after that.
    if (_screen == nullptr) {
        return;
    }
    if (_rxPending) {
        _rxPending = false;
        _draw(_screen, false);
        _rxShown = true;
        _rxClearing = true;
        _rxClearAt = steamiMillis() + RX_SHOW_MS;
    } else if (_rxClearing && static_cast<int32_t>(steamiMillis() - _rxClearAt) >= 0) {
        _rxClearing = false;
        rxClearNow();
    }
}

void SteamiRadio::rxClearNow() {
    // Clears the band when the received icon is on it.
    if (_rxShown) {
        _rxShown = false;
        if (_clear != nullptr) {
            _clear(_screen);
        }
    }
}

// ----------------------------------------------------------------------------
// Receiving
// ----------------------------------------------------------------------------

void SteamiRadio::listen(bool on) {
    if (!begin()) {
        return;
    }
    update();
    _listening = on;
    _listenOff = !on;
    if (!on) {
        if (_phase == Phase::ADVERTISING) {
            _armed = false;  // advertise without a break
        }
        return;
    }
    if (_phase == Phase::IDLE && !_armed) {
        start();
    } else if (_phase == Phase::ADVERTISING && !_armed) {
        arm(advertiseMs());
    }
}

int SteamiRadio::scan(uint32_t durationMs) {
    if (durationMs == 0 || !begin()) {
        return 0;
    }
    const SteamiLock::Guard guard(_busy);
    update();
    _hold = true;
    halt();
    clearTable();
    _phase = Phase::LISTENING;
    int count = 0;
    if (BLE.scan(true) == 1) {
        const uint32_t started = steamiMillis();
        while (steamiMillis() - started < durationMs) {
            BLE.poll();
            steamiSleepMs(1);
        }
        BLE.poll();
        BLE.stopScan();
        BLE.poll();
        const uint32_t now = steamiMillis();
        for (Device& d : _table) {
            if (d.used) {
                d.ticks = now;
                count++;
            }
        }
    } else {
        BLE.stopScan();  // GAP marks the scan as running before the stack answers
    }
    _phase = Phase::IDLE;
    _hold = false;
    start();
    return count;
}

int SteamiRadio::devices(SteamiString* out, int max, const char* prefix) {
    update();
    if (prefix == nullptr) {
        prefix = "";
    }
    const uint32_t now = steamiMillis();
    const Device* found[MAX_DEVICES];
    int n = 0;
    for (const Device& d : _table) {
        if (d.used && now - d.ticks <= _maxAge) {
            found[n++] = &d;
        }
    }
    // Strongest first; the same signal keeps the order in which they were first heard.
    for (int i = 1; i < n; i++) {
        const Device* d = found[i];
        int j = i - 1;
        while (j >= 0 && (found[j]->rssi < d->rssi ||
                          (found[j]->rssi == d->rssi && found[j]->order > d->order))) {
            found[j + 1] = found[j];
            j--;
        }
        found[j + 1] = d;
    }
    const size_t prefixLength = strlen(prefix);
    int written = 0;
    for (int i = 0; i < n && written < max; i++) {
        const char* label = found[i]->named ? found[i]->name : found[i]->address;
        if (strncmp(label, prefix, prefixLength) == 0) {
            out[written++] = SteamiString(label);
        }
    }
    return written;
}

const SteamiRadio::Device* SteamiRadio::find(const char* name) {
    update();
    if (name == nullptr) {
        return nullptr;
    }
    const Device* best = nullptr;
    for (const Device& d : _table) {
        if (d.used && matches(name, d.name, d.named, d.address) &&
            (best == nullptr || static_cast<int32_t>(d.ticks - best->ticks) > 0)) {
            best = &d;
        }
    }
    if (best == nullptr || steamiMillis() - best->ticks > _maxAge) {
        return nullptr;
    }
    return best;
}

bool SteamiRadio::heard(const char* name) {
    return find(name) != nullptr;
}

int SteamiRadio::rssi(const char* name) {
    const Device* d = find(name);
    return d == nullptr ? 0 : d->rssi;
}

bool SteamiRadio::hasValue(const char* name) {
    const Device* d = find(name);
    int v;
    return d != nullptr && d->hasData && steami_radio::decodeInteger(d->data, d->dataLength, v);
}

int SteamiRadio::value(const char* name) {
    const Device* d = find(name);
    int v = 0;
    if (d == nullptr || !d->hasData || !steami_radio::decodeInteger(d->data, d->dataLength, v)) {
        return 0;
    }
    return v;
}

bool SteamiRadio::hasText(const char* name) {
    const Device* d = find(name);
    char text[FRAME_MAX];
    return d != nullptr && d->hasData &&
           steami_radio::decodeText(d->data, d->dataLength, text, sizeof(text));
}

SteamiString SteamiRadio::text(const char* name) {
    const Device* d = find(name);
    char text[FRAME_MAX];
    if (d == nullptr || !d->hasData ||
        !steami_radio::decodeText(d->data, d->dataLength, text, sizeof(text))) {
        return SteamiString("");
    }
    return SteamiString(text);
}

bool SteamiRadio::received(const char* name) {
    update();
    if (name == nullptr) {
        return false;
    }
    bool fresh = false;
    for (Device& d : _table) {
        if (d.used && d.fresh && matches(name, d.name, d.named, d.address)) {
            d.fresh = false;
            fresh = true;
        }
    }
    return fresh;
}

void SteamiRadio::end() {
    if (_status != SteamiStatus::OK) {
        return;
    }
    _hold = true;
    halt();
    _rxPending = false;
    _rxClearing = false;
    rxClearNow();
    for (SteamiRadioMessage& m : _queue) {
        m = SteamiRadioMessage();
    }
    _queueHead = 0;
    _queueCount = 0;
    _reassembler.reset();
    _haveLastMessage = false;
    _sniffing = false;
    _frameHead = 0;
    _frameCount = 0;
    BLE.setEventHandler(BLEDiscovered, nullptr);
    if (_active == this) {
        _active = nullptr;
    }
    _frameLength = 0;
    _listening = false;
    _listenOff = false;
    _listenSinceSet = false;
    clearTable();
    _hold = false;
    _status = SteamiStatus::NOT_STARTED;
}

// ----------------------------------------------------------------------------
// Background
// ----------------------------------------------------------------------------

void SteamiRadio::update() {
    if (_status != SteamiStatus::OK) {
        return;
    }
    BLE.poll();
    serveActivity();
    if (_hold || !_armed || static_cast<int32_t>(steamiMillis() - _due) < 0) {
        return;
    }
    _armed = false;
    switch (_phase) {
        case Phase::ADVERTISING:
            if (_listening) {
                quiet();
                _turnSince = steamiMillis();
                listenPhase();
            }
            break;
        case Phase::LISTENING:
            BLE.stopScan();
            _phase = Phase::IDLE;
            start();
            break;
        case Phase::IDLE:
            start();  // a start the stack refused
            break;
    }
}

bool SteamiRadio::advertiseNow() {
    // BLEAdvertisingData keeps the address of the frame, not a copy: _frame stays in the object.
    _advertisingData.setRawData(_frame, _frameLength);
    BLE.setAdvertisingData(_advertisingData);
    BLE.setConnectable(false);
    BLE.setAdvertisingInterval(static_cast<uint16_t>(_intervalMs * 8u / 5u));  // 0.625 ms steps
    return BLE.advertise() == 1;
}

void SteamiRadio::quiet() {
    BLE.stopAdvertise();
    _phase = Phase::IDLE;
}

void SteamiRadio::start() {
    // From idle, start what the sketch asks for: advertise (with a switch to listening when it
    // listens too), or listen.
    if (_phase != Phase::IDLE || _hold || _status != SteamiStatus::OK) {
        return;
    }
    if (_sniffing) {
        listenPhase();
        return;
    }
    if (_frameLength > 0 && !hearing()) {
        if (!advertiseNow()) {
            // A stopScan() the stack refused leaves the scan running, and every advertisement
            // refused: stop it again before the next try.
            BLE.stopScan();
            arm(RETRY_MS);
            return;
        }
        _phase = Phase::ADVERTISING;
        if (_listening) {
            arm(advertiseMs());
        } else {
            _armed = false;
        }
    } else if (_listening) {
        listenPhase();
    } else {
        _armed = false;
    }
}

bool SteamiRadio::hearing() const {
    // True while another board sends a message: advertising now would make this board deaf to the
    // next frames, and to the end of the message, which waitQuiet() needs. Bounded, or a talkative
    // room would silence it.
    const uint32_t now = steamiMillis();
    return _listening && _haveLastMessage && now - _lastMessage < MSG_QUIET_MS &&
           now - _turnSince < MSG_LISTEN_MAX_MS;
}

void SteamiRadio::listenPhase() {
    _phase = Phase::LISTENING;
    if (BLE.scan(true) != 1) {
        BLE.stopScan();  // GAP marks the scan as running before the stack answers
        _phase = Phase::IDLE;
        arm(RETRY_MS);
        return;
    }
    arm(_frameLength > 0 && !_sniffing ? _draws.turn() : LISTEN_MS + _draws.jitter());
}

void SteamiRadio::arm(uint32_t ms) {
    _due = steamiMillis() + ms;
    _armed = true;
}

void SteamiRadio::halt() {
    // Stop advertising or scanning now.
    _armed = false;
    if (_phase == Phase::ADVERTISING) {
        BLE.stopAdvertise();
    } else if (_phase == Phase::LISTENING) {
        BLE.stopScan();
    }
    _phase = Phase::IDLE;
}

uint32_t SteamiRadio::advertiseMs() const {
    const uint32_t turn = _draws.turn();
    return turn > _intervalMs ? turn : _intervalMs;
}

// xorshift32.
uint32_t SteamiRadio::draw() {
    _seed ^= _seed << 13;
    _seed ^= _seed >> 17;
    _seed ^= _seed << 5;
    return _seed;
}

uint32_t SteamiRadio::drawTurn() {
    return TURN_MS + ((draw() >> 8) & 0xFF);  // 100 to 355 ms
}

uint8_t SteamiRadio::drawJitter() {
    return static_cast<uint8_t>(draw() & 0x7F);  // 0 to 127 ms
}

uint8_t SteamiRadio::drawMsgid() {
    return static_cast<uint8_t>(draw() >> 8);
}

void SteamiRadio::onDiscovered(BLEDevice device) {
    if (_active == nullptr) {
        return;
    }
    uint8_t adv[2 * FRAME_MAX];
    const int length = device.advertisementData(adv, sizeof(adv));
    const SteamiString address = device.address();
    _active->heardFrame(address.c_str(), device.rssi(), adv, length);
}

void SteamiRadio::heardFrame(const char* address, int rssi, const uint8_t* adv, int length) {
    char key[18];
    snprintf(key, sizeof(key), "%s", address);
    for (char* c = key; *c != '\0'; c++) {
        *c = static_cast<char>(tolower(static_cast<unsigned char>(*c)));
    }
    if (strcmp(key, _address) == 0) {
        return;  // the board itself
    }
    char name[NAME_SIZE];
    bool hasName;
    const uint8_t* data;
    int dataLength;
    steami_radio::parseFields(adv, length, name, sizeof(name), hasName, data, dataLength);
    const uint32_t now = steamiMillis();
    if (_sniffing) {
        if (data != nullptr && dataLength >= steami_radio_msg::HEADER &&
            dataLength <= steami_radio_msg::FRAME_MAX && data[0] == steami_radio_msg::MARKER) {
            if (_frameCount == FRAME_QUEUE_SIZE) {
                _frameHead = static_cast<uint8_t>((_frameHead + 1) % FRAME_QUEUE_SIZE);
                _frameCount--;
            }
            SteamiRadioFrame& slot = _frameQueue[(_frameHead + _frameCount) % FRAME_QUEUE_SIZE];
            memcpy(slot.data, data, static_cast<size_t>(dataLength));
            slot.length = static_cast<uint8_t>(dataLength);
            slot.rssi = static_cast<int8_t>(rssi);
            _frameCount++;
        }
        return;
    }
    // A message frame (marker, then 6 bytes of header) is no state frame: the 1 and 2 bytes of a
    // value, or 0x02 of a text, never look like it. It goes to the messages, not to the table.
    if (data != nullptr && dataLength >= steami_radio_msg::HEADER &&
        data[0] == steami_radio_msg::MARKER) {
        _lastMessage = now;
        _haveLastMessage = true;
        for (Device& d : _table) {
            if (d.used && strcmp(d.address, key) == 0) {  // it sends a message: it is still there
                d.rssi = static_cast<int8_t>(rssi);
                d.ticks = now;
            }
        }
        heardMessage(data, dataLength, now);
        return;
    }
    Device* device = nullptr;
    Device* freeSlot = nullptr;
    for (Device& d : _table) {
        if (d.used && strcmp(d.address, key) == 0) {
            device = &d;
            break;
        }
        if (!d.used && freeSlot == nullptr) {
            freeSlot = &d;
        }
    }
    if (device == nullptr) {
        if (freeSlot == nullptr) {
            forgetOne(now);
            for (Device& d : _table) {
                if (!d.used) {
                    freeSlot = &d;
                    break;
                }
            }
        }
        device = freeSlot;
        *device = Device{};
        device->used = true;
        device->order = _order++;
        snprintf(device->address, sizeof(device->address), "%s", key);
    }
    if (hasName) {
        // An empty name field: the device is listed by its address, as with MicroPython.
        snprintf(device->name, sizeof(device->name), "%s", name);
        device->named = name[0] != '\0';
    }
    // STM32duinoBLE joins a scan response to its advertisement: the data is the first field 0xFF.
    if (data == nullptr || dataLength < 0) {
        device->hasData = false;
        device->dataLength = 0;
    } else {
        device->hasData = true;
        const int kept = dataLength <= static_cast<int>(sizeof(device->data)) ? dataLength : 0;
        memcpy(device->data, data, kept);
        device->dataLength = static_cast<uint8_t>(kept);
    }
    device->rssi = static_cast<int8_t>(rssi);
    device->ticks = now;
    device->fresh = true;
}

void SteamiRadio::forgetOne(uint32_t now) {
    // Drop the device heard first, an unnamed one when there is one.
    Device* oldest = nullptr;
    for (Device& d : _table) {
        if (!d.used) {
            continue;
        }
        if (oldest == nullptr || (!d.named && oldest->named) ||
            (d.named == oldest->named && now - d.ticks > now - oldest->ticks)) {
            oldest = &d;
        }
    }
    if (oldest != nullptr) {
        oldest->used = false;
    }
}

void SteamiRadio::clearTable() {
    for (Device& d : _table) {
        d = Device{};
    }
}

#endif  // STEAMI_TARGET_CODAL || __has_include(<STM32duinoBLE.h>)
