// SPDX-License-Identifier: GPL-3.0-or-later
// A Jacdac cable with its modules, for the native Jacdac suites: the counterpart of
// tests/fake_machine/jacdac_line.py in micropython-steami-lib. Frames are built here
// independently of the library. Time moves with delay() of the Arduino mock: the line
// installs a clock hook so that its modules announce every 500 ms.
#pragma once

#include <stdint.h>

#include <deque>
#include <functional>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

#include "Arduino.h"
#include "JacdacPort.h"
#include "JacdacQuiet.h"
#include "SteamiJacdac_const.h"

using Bytes = std::vector<uint8_t>;

inline Bytes fakeJacdacHex(const char* hex) {
    Bytes out;
    auto nibble = [](char c) -> uint8_t { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
    for (size_t i = 0; hex[i] && hex[i + 1]; i += 2) {
        out.push_back(static_cast<uint8_t>(nibble(hex[i]) << 4 | nibble(hex[i + 1])));
    }
    return out;
}

inline uint16_t fakeJacdacCrc(const Bytes& data, size_t from) {
    uint16_t c = 0xFFFF;
    for (size_t i = from; i < data.size(); i++) {
        c ^= static_cast<uint16_t>(data[i] << 8);
        for (int b = 0; b < 8; b++) {
            c = (c & 0x8000) ? static_cast<uint16_t>((c << 1) ^ 0x1021)
                             : static_cast<uint16_t>(c << 1);
        }
    }
    return c;
}

/// A Jacdac frame with one packet.
inline Bytes fakeJacdacFrame(const Bytes& id, uint8_t flags, uint8_t index, uint16_t command,
                             const Bytes& payload = {}) {
    Bytes packet = {static_cast<uint8_t>(payload.size()), index,
                    static_cast<uint8_t>(command & 0xFF), static_cast<uint8_t>(command >> 8)};
    packet.insert(packet.end(), payload.begin(), payload.end());
    while (packet.size() % 4) {
        packet.push_back(0);
    }
    Bytes frame = {0, 0, static_cast<uint8_t>(packet.size()), flags};
    frame.insert(frame.end(), id.begin(), id.end());
    frame.insert(frame.end(), packet.begin(), packet.end());
    uint16_t crc = fakeJacdacCrc(frame, 2);
    frame[0] = crc & 0xFF;
    frame[1] = crc >> 8;
    return frame;
}

inline Bytes fakeJacdacU32(uint32_t v) {
    return {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v >> 16),
            static_cast<uint8_t>(v >> 24)};
}

/// A module on the line: announces, answers gets, records sets and commands.
struct FakeJacdacDevice {
    Bytes id;
    std::vector<uint32_t> services;
    std::map<std::pair<uint8_t, uint16_t>, Bytes> registers;  // (service index, register)
    uint8_t restarts = 1;
    bool answersServices = false;
    bool acks = true;
    bool silent = false;
    int ackAfter = 0;  // sets ignored before an ACK
    int attempts = 0;
    std::vector<std::tuple<uint8_t, uint16_t, Bytes>> writes;    // (index, register, payload)
    std::vector<std::tuple<uint8_t, uint16_t, Bytes>> commands;  // (index, command, payload)
    uint8_t counter = 0;
    bool announced = false;
    uint32_t lastAnnounce = 0;

    FakeJacdacDevice(const char* idHex, std::vector<uint32_t> classes)
        : id(fakeJacdacHex(idHex)), services(std::move(classes)) {}
    FakeJacdacDevice(const FakeJacdacDevice&) = default;
    FakeJacdacDevice& operator=(const FakeJacdacDevice&) = default;
    virtual ~FakeJacdacDevice() = default;

    /// The value a get of `reg` on service `index` returns.
    FakeJacdacDevice& reg(uint16_t r, Bytes value, uint8_t index = 1) {
        registers[{index, r}] = std::move(value);
        return *this;
    }

    FakeJacdacDevice& product(uint32_t identifier) {
        return reg(0x181, fakeJacdacU32(identifier), 0);
    }

    /// One more announce: its counter climbs each time, as in the modules (jacdac-c).
    Bytes announce() {
        Bytes payload = {static_cast<uint8_t>(restarts & 0x0F), 0, 0, 0};
        if (restarts < 15) {
            restarts++;
        }
        for (uint32_t c : services) {
            Bytes b = fakeJacdacU32(c);
            payload.insert(payload.end(), b.begin(), b.end());
        }
        return fakeJacdacFrame(id, 0x00, 0, 0x0000, payload);
    }

    /// Frames this module sends back for a frame it receives.
    virtual std::vector<Bytes> handle(const Bytes& data) {
        std::vector<Bytes> out;
        const uint8_t flags = data[3];
        Bytes deviceId(data.begin() + 4, data.begin() + 12);
        std::vector<std::tuple<uint8_t, uint16_t, Bytes>> packets;
        size_t p = 12;
        while (p + 4 <= 12u + data[2]) {
            uint8_t n = data[p];
            packets.emplace_back(data[p + 1], data[p + 2] | data[p + 3] << 8,
                                 Bytes(data.begin() + p + 4, data.begin() + p + 4 + n));
            p += (4 + n + 3) & ~3u;
        }
        if (flags & 0x04) {
            if (!(deviceId[4] == 0xAA && deviceId[5] == 0xAA && deviceId[6] == 0xAA &&
                  deviceId[7] == 0xAA)) {
                return out;  // no broadcast mark: real modules drop it
            }
            uint32_t cls = deviceId[0] | deviceId[1] << 8 | deviceId[2] << 16 |
                           static_cast<uint32_t>(deviceId[3]) << 24;
            for (auto& packet : packets) {
                if (cls == 0 && std::get<1>(packet) == 0 && answersServices) {
                    out.push_back(announce());
                }
            }
            return out;
        }
        if (deviceId != id || !(flags & 0x01) || silent) {
            return out;
        }
        for (auto& packet : packets) {
            uint8_t index = std::get<0>(packet);
            uint16_t command = std::get<1>(packet);
            uint16_t kind = command & 0xF000;
            uint16_t r = command & 0x0FFF;
            if (kind == 0x1000 && registers.count({index, r})) {
                out.push_back(fakeJacdacFrame(id, 0x00, index, command, registers[{index, r}]));
            } else if (kind == 0x2000) {
                attempts++;
                if (attempts > ackAfter) {
                    writes.emplace_back(index, r, std::get<2>(packet));
                    registers[{index, r}] = std::get<2>(packet);
                    if ((flags & 0x02) && acks) {
                        out.push_back(fakeJacdacFrame(id, 0x00, 0x3F, data[0] | data[1] << 8));
                    }
                }
            } else {
                commands.push_back(packet);
                if (kind == 0 && (flags & 0x02) && acks) {  // any frame can ask for it
                    out.push_back(fakeJacdacFrame(id, 0x00, 0x3F, data[0] | data[1] << 8));
                }
            }
        }
        return out;
    }

    Bytes event(uint8_t index, uint8_t code, const Bytes& payload = {}) {
        counter = (counter + 1) & 0x7F;
        return fakeJacdacFrame(id, 0x00, index, 0x8000 | counter << 8 | code, payload);
    }
};

/// A sensor of the kit B: it sleeps after a power-up, as the real ones do. Asleep, it answers
/// `stale` (empty: nothing) and tells no event. Its intensity register (0x001) wakes it; it
/// measures `wakeMs` later (70 ms for the real Accelerometer, 175 ms for the Env Sensor).
struct SleepingJacdacSensor : FakeJacdacDevice {
    Bytes stale;
    uint32_t wakeMs = 175;
    std::map<uint8_t, uint32_t> woken;  // service index -> millis() of the wake-up
    // The real Env Sensor: once awake, it still tells "initializing" until a reading is asked.
    bool readyOnceAsked = false;
    std::map<uint8_t, bool> asked;  // service index -> a reading was asked while awake

    using FakeJacdacDevice::FakeJacdacDevice;

    bool awake(uint8_t index = 1) const {
        auto since = woken.find(index);
        return since != woken.end() && millis() - since->second >= wakeMs;
    }

    /// A reset: asleep again, and the announce counter goes back to 1.
    void restart() {
        woken.clear();
        asked.clear();
        restarts = 1;
    }

    std::vector<Bytes> handle(const Bytes& data) override {
        const uint8_t index = data[13];
        const uint16_t command = data[14] | data[15] << 8;
        const bool mine = Bytes(data.begin() + 4, data.begin() + 12) == id && !silent;
        if (mine && command == 0x2001) {
            if (data[16]) {
                woken.emplace(index, millis());
            } else {
                woken.erase(index);
            }
        } else if (mine && command == 0x1103) {
            const bool ready = awake(index) && (!readyOnceAsked || asked[index]);
            const uint8_t status = ready ? 0 : (woken.count(index) ? 1 : 3);
            return {fakeJacdacFrame(id, 0x00, index, command, {status, 0, 0, 0})};
        } else if (mine && command == 0x1101 && awake(index)) {
            asked[index] = true;
        } else if (mine && command == 0x1101 && !awake(index)) {
            if (stale.empty()) {
                return {};
            }
            return {fakeJacdacFrame(id, 0x00, index, command, stale)};
        }
        return FakeJacdacDevice::handle(data);
    }
};

/// A sensor as the reference firmware of jacdac-c makes them (services/jd_sensor.c): it measures
/// only once asked, so its first reading may be a 0, and it answers "command not implemented"
/// (0x0003: the command and the CRC of the frame) for a register it lacks.
struct ReferenceJacdacSensor : SleepingJacdacSensor {
    using SleepingJacdacSensor::SleepingJacdacSensor;

    std::vector<Bytes> handle(const Bytes& data) override {
        const uint8_t index = data[13];
        const uint16_t command = data[14] | data[15] << 8;
        const uint16_t r = command & 0x0FFF;
        const bool mine = Bytes(data.begin() + 4, data.begin() + 12) == id && !silent;
        if (mine && (command & 0xF000) == 0x1000 && r != 0x103 && !registers.count({index, r})) {
            return {
                fakeJacdacFrame(id, 0x00, index, 0x0003, {data[14], data[15], data[0], data[1]})};
        }
        return SleepingJacdacSensor::handle(data);
    }
};

/// A sensor that answers a get of its reading with the frame `answer`, byte for byte.
struct ReplayJacdacSensor : FakeJacdacDevice {
    Bytes request;  // the get of the board, byte for byte
    Bytes answer;

    using FakeJacdacDevice::FakeJacdacDevice;

    std::vector<Bytes> handle(const Bytes& data) override {
        if (data == request) {
            return {answer};
        }
        return data[14] == 0x01 && data[15] == 0x11 ? std::vector<Bytes>{}
                                                    : FakeJacdacDevice::handle(data);
    }
};

/// A frame of a module told by its times on the line (micros()): a start pulse of 12 us, the
/// start gap, `bytes` bytes of 10 us, the final break of 12 us. Only for receiving(): its bytes
/// are not given to read().
struct FakeJacdacTraffic {
    uint32_t start;
    uint32_t gapUs;
    uint32_t bytes;

    uint32_t firstByte() const { return start + 12 + gapUs; }
    uint32_t end() const { return firstByte() + 10 * bytes + 12; }
    /// The USART of the board is busy: from the first start bit to the end of the frame.
    bool busyAt(uint32_t t) const { return t - firstByte() < end() - firstByte(); }
    bool lowAt(uint32_t t) const { return t - start < 12 || busyAt(t); }
    uint32_t receivedAt(uint32_t t) const {
        if (static_cast<int32_t>(t - firstByte()) < 0) {
            return 0;
        }
        const uint32_t n = (t - firstByte()) / 10;
        return n < bytes ? n : bytes;
    }
};

/// The Jacdac cable seen from the board: a JacdacPort.
class FakeJacdacLine : public JacdacPort {
   public:
    std::deque<uint8_t> rx;
    std::vector<FakeJacdacDevice*> devices;
    std::vector<Bytes> sent;
    std::vector<uint32_t> sentAt;   // micros() when each of them started
    std::vector<uint32_t> endedAt;  // and when it ended: a frame takes time on the line
    // False: the board does not hear its own frames, a test of what the bus remembers of them.
    bool echo = true;
    int sentFromIsr = 0;    // how many of them went out with interrupts on
    int receivingFor = 0;   // receiving() answers true this many times
    int receivingSkip = 0;  // after it answered false this many times
    int receivingCalls = 0;
    // True: receiving() looks at `traffic` on the simulated clock instead, as the port of the
    // board does: for `quietUs` microseconds (the clock moves by 1 us per look), or once at the
    // USART alone when `quietUs` is 0.
    bool timed = false;
    uint32_t quietUs = 0;
    std::vector<FakeJacdacTraffic> traffic;
    int reads = 0;
    size_t readChunk = SIZE_MAX;   // at most this many bytes per read()
    std::function<void()> onRead;  // run at each read(), before the bytes are given

    FakeJacdacLine() {
        clockHook() = [this] { tick(); };
    }
    ~FakeJacdacLine() override { clockHook() = nullptr; }

    void begin() override {}

    size_t read(uint8_t* out, size_t cap) override {
        reads++;
        if (onRead) {
            std::function<void()> hook = onRead;
            hook();
        }
        size_t n = 0;
        while (n < cap && n < readChunk && !rx.empty()) {
            out[n++] = rx.front();
            rx.pop_front();
        }
        return n;
    }

    void send(const uint8_t* frame, size_t n) override {
        Bytes data(frame, frame + n);
        sent.push_back(data);
        sentAt.push_back(micros());
        delayMicroseconds(100 + 10 * static_cast<uint32_t>(n));  // the pulses, 10 us per byte
        endedAt.push_back(micros());
        if (echo) {
            inject(data);  // TX and RX are tied: the board hears its own frame
        }
        for (FakeJacdacDevice* d : std::vector<FakeJacdacDevice*>(devices)) {
            for (Bytes& answer : d->handle(data)) {
                inject(answer);
            }
        }
    }

    void sendFromIsr(const uint8_t* frame, size_t n) override {
        sentFromIsr++;
        send(frame, n);
    }

    void boardId(uint8_t id[JACDAC_ID_SIZE]) override {
        for (uint8_t i = 0; i < JACDAC_ID_SIZE; i++) {
            id[i] = static_cast<uint8_t>(0xB0 + i);
        }
    }

    /// The client announces the board sent.
    std::vector<Bytes> clientAnnounces() const {
        std::vector<Bytes> out;
        for (const Bytes& f : sent) {
            if (f[3] == 0 && f[13] == 0 && f[14] == 0 && f[15] == 0 && (f[17] & 0x08)) {
                out.push_back(f);
            }
        }
        return out;
    }

    /// How many gets of register `reg` the board sent, to any module. A sensor woken up is asked
    /// its first reading with the same frame: count from after the first read.
    size_t gets(uint16_t reg) const {
        size_t n = 0;
        for (const Bytes& f : sent) {
            n += f.size() >= 16 && (f[3] & 0x01) && (f[14] | f[15] << 8) == (0x1000 | reg);
        }
        return n;
    }

    bool receiving() override {
        receivingCalls++;
        if (timed) {
            if (busy()) {
                return true;
            }
            return quietUs != 0 && !jacdacLineQuiet(*this, quietUs);
        }
        if (receivingSkip > 0) {
            receivingSkip--;
            return false;
        }
        if (receivingFor > 0) {
            receivingFor--;
            return true;
        }
        return false;
    }

    // What jacdacLineQuiet() looks at, on the simulated clock.
    uint32_t now() { return ++microsClock(); }
    bool low() const {
        for (const FakeJacdacTraffic& t : traffic) {
            if (t.lowAt(micros())) {
                return true;
            }
        }
        return false;
    }
    size_t received() const {
        size_t n = 0;
        for (const FakeJacdacTraffic& t : traffic) {
            n += t.receivedAt(micros());
        }
        return n;
    }
    bool busy() const {
        for (const FakeJacdacTraffic& t : traffic) {
            if (t.busyAt(micros())) {
                return true;
            }
        }
        return false;
    }

    void plug(FakeJacdacDevice& d, bool announce = true) {
        devices.push_back(&d);
        d.announced = false;
        if (announce) {
            inject(d.announce());
            d.announced = true;
            d.lastAnnounce = millis();
        }
    }

    void unplug(FakeJacdacDevice& d) {
        for (size_t i = 0; i < devices.size(); i++) {
            if (devices[i] == &d) {
                devices.erase(devices.begin() + i);
                return;
            }
        }
    }

    void inject(const Bytes& data, bool breakByte = true) {
        if (breakByte) {
            rx.push_back(0x00);
        }
        rx.insert(rx.end(), data.begin(), data.end());
    }

    void announceAll() {
        for (FakeJacdacDevice* d : devices) {
            inject(d->announce());
            d->announced = true;
            d->lastAnnounce = millis();
        }
    }

    void emit(FakeJacdacDevice& d, uint8_t index, uint8_t code, const Bytes& payload = {},
              int repeats = 3) {
        Bytes data = d.event(index, code, payload);
        for (int k = 0; k < repeats; k++) {
            inject(data);
        }
    }

    void tick() {
        uint32_t now = millis();
        for (FakeJacdacDevice* d : devices) {
            if (!d->announced || now - d->lastAnnounce >= 500) {
                inject(d->announce());
                d->announced = true;
                d->lastAnnounce = now;
            }
        }
    }
};
