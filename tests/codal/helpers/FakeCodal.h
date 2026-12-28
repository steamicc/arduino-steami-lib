// SPDX-License-Identifier: GPL-3.0-or-later

// The part of CODAL that codal/ uses, for the tests on the computer. The names and the values are
// those of codal-core and codal-stm32: `make codal-build` compiles the same sources with the real
// ones.
//
// Time only moves in fiber_sleep(): the ticks due meanwhile run there, as another fiber would.
// FakeFibers.h adds real fibers, which take turns.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <vector>

#include "I2CDevice.h"

#define DEVICE_ID_ACCELEROMETER 5
#define DEVICE_ID_COMPASS 6
#define DEVICE_ID_THERMOMETER 8
#define DEVICE_ID_LIGHT_SENSOR 17
#define DEVICE_ID_SYSTEM_MICROPHONE 20
#define DEVICE_ID_DISTANCE 25
#define DEVICE_ID_GYROSCOPE 26
#define DEVICE_ID_HUMIDITY 27
#define DEVICE_ID_PRESSURE 28
#define DEVICE_ID_BUTTON_A 1
#define DEVICE_ID_BUTTON_B 2
#define DEVICE_ID_BUTTON_UP 2000
#define DEVICE_ID_BUTTON_DOWN 2001
#define DEVICE_ID_BUTTON_LEFT 2002
#define DEVICE_ID_BUTTON_RIGHT 2003
#define DEVICE_BUTTON_EVT_DOWN 1
#define DEVICE_BUTTON_EVT_UP 2
#define DEVICE_PIN_INTERRUPT_ON_EDGE 1
#define MESSAGE_BUS_LISTENER_DROP_IF_BUSY 0x0020

enum ErrorCode {
    DEVICE_OK = 0,
    DEVICE_INVALID_PARAMETER = -1001,
    DEVICE_NOT_SUPPORTED = -1002,
    DEVICE_NO_RESOURCES = -1005,
    DEVICE_I2C_ERROR = -1010,
};

namespace codal {

// ---------------------------------------------------------------- Events

class Event {
   public:
    uint16_t source;
    uint16_t value;
    Event(uint16_t source, uint16_t value);  // sends it
};

class EventModel {
   public:
    static inline EventModel* defaultEventBus = nullptr;

    template <class T>
    int listen(uint16_t id, uint16_t value, T* object, void (T::*handler)(Event), uint16_t flags) {
        // As the real bus: a listener just removed is still there. It comes back, with an error.
        for (auto& l : listeners) {
            if (l->id == id && l->value == value && l->object == object) {
                l->removed = false;
                return DEVICE_NOT_SUPPORTED;
            }
        }
        if (full) {
            return DEVICE_NOT_SUPPORTED;
        }
        listeners.push_back(std::make_shared<Listener>(
            Listener{id, value, flags, object, [=](Event e) { (object->*handler)(e); }}));
        return DEVICE_OK;
    }

    template <class T>
    int ignore(uint16_t id, uint16_t value, T* object, void (T::*)(Event)) {
        for (auto& l : listeners) {
            if (l->id == id && l->value == value && l->object == object) {
                l->removed = true;
            }
        }
        return DEVICE_OK;
    }

    void send(Event e) {
        sent.push_back(e);
        const auto now = listeners;
        for (auto& l : now) {
            if (l->removed || l->id != e.source || l->value != e.value) {
                continue;
            }
            if (l->busy && (l->flags & MESSAGE_BUS_LISTENER_DROP_IF_BUSY)) {
                dropped++;
                continue;
            }
            l->busy = true;
            l->call(e);
            l->busy = false;
        }
    }

    int active() const {
        int n = 0;
        for (auto& l : listeners) {
            n += l->removed ? 0 : 1;
        }
        return n;
    }

    int count(uint16_t source) const {
        int n = 0;
        for (auto& e : sent) {
            n += e.source == source ? 1 : 0;
        }
        return n;
    }

    bool full = false;  // refuses new listeners
    std::vector<Event> sent;
    int dropped = 0;

   private:
    struct Listener {
        uint16_t id, value, flags;
        void* object;
        std::function<void(Event)> call;
        bool busy = false;
        bool removed = false;
    };
    std::vector<std::shared_ptr<Listener>> listeners;
};

inline Event::Event(uint16_t source, uint16_t value) : source(source), value(value) {
    if (EventModel::defaultEventBus != nullptr) {
        EventModel::defaultEventBus->send(*this);
    }
}

// ---------------------------------------------------------------- Time

struct FakeTimer {
    struct Tick {
        uint64_t period, next;
        uint16_t id, value;
    };
    uint64_t now = 0;
    uint64_t waitedUs = 0;
    size_t slots = 10;
    std::vector<Tick> ticks;
};
inline FakeTimer fakeTimer;

inline uint64_t system_timer_current_time() {
    return fakeTimer.now;
}

// Too short to move the time, which counts in milliseconds here.
inline int system_timer_wait_us(uint32_t us) {
    fakeTimer.waitedUs += us;
    return DEVICE_OK;
}

inline int system_timer_event_every(uint64_t period, uint16_t id, uint16_t value) {
    if (fakeTimer.ticks.size() >= fakeTimer.slots) {
        return DEVICE_NO_RESOURCES;
    }
    fakeTimer.ticks.push_back({period, fakeTimer.now + period, id, value});
    return DEVICE_OK;
}

inline int system_timer_cancel_event(uint16_t id, uint16_t value) {
    auto& t = fakeTimer.ticks;
    for (size_t i = t.size(); i-- > 0;) {
        if (t[i].id == id && t[i].value == value) {
            t.erase(t.begin() + static_cast<long>(i));
        }
    }
    return DEVICE_OK;
}

inline void advanceTime(unsigned long ms) {
    const uint64_t end = fakeTimer.now + ms;
    while (fakeTimer.now < end) {
        fakeTimer.now++;
        for (size_t i = 0; i < fakeTimer.ticks.size(); i++) {
            auto& t = fakeTimer.ticks[i];
            if (t.next <= fakeTimer.now) {
                t.next += t.period;
                Event(t.id, t.value);  // may change the list of ticks
            }
        }
    }
}

inline std::function<void(unsigned long)> onFiberSleep;  // set by FakeFibers.h

inline void fiber_sleep(unsigned long ms) {
    if (onFiberSleep) {
        onFiberSleep(ms);
    } else {
        advanceTime(ms);
    }
}

// ---------------------------------------------------------------- Pins

enum class PullMode : uint8_t { None = 0, Down, Up };

class STM32Pin {
   public:
    int setDigitalValue(int value) {
        if (levels.empty() || disconnected) {
            taken = false;  // the real one configures the pin only then
            disconnected = false;
        }
        input = false;
        levels.push_back(value);
        return DEVICE_OK;
    }
    // As the real one, it turns the pin into an input.
    int getDigitalValue() {
        input = true;
        return wire;
    }
    int setPull(PullMode mode) {
        pull = mode;
        eventType = 0;  // the real one disconnects the pin
        return DEVICE_OK;
    }
    int setIRQ(void (*handler)(int)) {
        irq = handler;
        return DEVICE_OK;
    }
    int eventOn(int type) {
        input = true;
        eventType = type;
        return DEVICE_OK;
    }
    // What a button does on the wire: an edge runs the interrupt.
    void drive(int value) {
        const bool edge = wire != value;
        wire = value;
        if (edge && eventType == DEVICE_PIN_INTERRUPT_ON_EDGE && irq != nullptr) {
            irq(value);
        }
    }
    void disconnect() { disconnected = true; }
    int level() const { return levels.empty() ? -1 : levels.back(); }

    std::vector<int> levels;  // written so far
    bool disconnected = false;
    bool input = false;
    int wire = 1;  // the level given by the outside
    PullMode pull = PullMode::None;
    int eventType = 0;
    void (*irq)(int) = nullptr;
    bool taken = false;  // given to a peripheral: the level written is not on the wire
};

// ---------------------------------------------------------------- SPI

// Keeps the bytes sent, with the levels of the D/C and CS pins of a display. As the real one, it
// keeps the bytes of a transaction in memory, sends them at the end, and takes its MISO pin at the
// start unless disableMISO() was called.
class STM32SPI {
   public:
    struct Byte {
        uint8_t value;
        bool isData;
        bool selected;
        bool dcDriven;
    };

    STM32SPI() = default;
    STM32SPI(STM32Pin& miso, STM32Pin& cs) : _miso(&miso), _cs(&cs) {}

    int setFrequency(uint32_t value) {
        frequency = value;
        return DEVICE_OK;
    }
    int setMode(int value, int = 8) {
        mode = value;
        return DEVICE_OK;
    }
    void disableMISO() { _withMiso = false; }

    void beginTransaction() {
        if (_open) {
            return;
        }
        _open = true;
        _queue.clear();
        transactions++;
        if (_withMiso) {
            _miso->taken = true;
        }
    }
    void writeTransaction(uint8_t value) {
        if (_open) {
            _queue.push_back(value);
        }
    }
    std::vector<uint8_t> endTransaction(uint32_t = 1000, bool = false) {
        std::vector<uint8_t> answers;
        if (_open) {
            longest = _queue.size() > longest ? _queue.size() : longest;
            for (uint8_t value : _queue) {
                record(value);
            }
            answers.resize(_queue.size());
        }
        _open = false;
        return answers;
    }
    bool open() const { return _open; }

    std::vector<Byte> sent;
    uint32_t frequency = 14000000;
    int mode = -1;
    int transactions = 0;
    size_t longest = 0;  // bytes kept in memory by a transaction

   protected:
    void record(uint8_t value) {
        sent.push_back({value, _miso->level() == 1, _cs->level() == 0, !_miso->taken});
    }

   private:
    STM32Pin* _miso = nullptr;
    STM32Pin* _cs = nullptr;
    bool _open = false;
    bool _withMiso = true;
    std::vector<uint8_t> _queue;
};

// ---------------------------------------------------------------- I2C

// Chips made of 256 registers, or 65536 for the VL53L1X (0x29), as in the Wire mock. As the real
// one, it has its addresses on 8 bits.
class STM32I2C {
   public:
    struct Frame {
        uint16_t address;
        std::vector<uint8_t> bytes;
        bool repeated;
    };

    int write(uint16_t address, uint8_t* data, int length, bool repeated) {
        frames.push_back({address, {data, data + length}, repeated});
        if (devices.count(address) != 0) {
            return devices[address]->onWrite(frames.back().bytes) == 0 ? DEVICE_OK
                                                                       : DEVICE_I2C_ERROR;
        }
        if (chips.count(address) == 0) {
            return DEVICE_I2C_ERROR;
        }
        Chip& chip = chips[address];
        const int header = wide(address) ? 2 : 1;
        if (length >= header) {
            chip.current = header == 2 ? static_cast<uint16_t>((data[0] << 8) | data[1]) : data[0];
        }
        for (int i = header; i < length; i++) {
            chip.registers[chip.current] =
                stored ? stored(static_cast<uint8_t>(chip.current), data[i]) : data[i];
            chip.current = next(address, chip.current);
        }
        return DEVICE_OK;
    }

    int read(uint16_t address, uint8_t* data, int length, bool) {
        if (devices.count(address) != 0) {
            const auto bytes = devices[address]->onRead(static_cast<size_t>(length));
            if (bytes.size() != static_cast<size_t>(length)) {
                return DEVICE_I2C_ERROR;
            }
            std::copy(bytes.begin(), bytes.end(), data);
            return DEVICE_OK;
        }
        if (chips.count(address) == 0 || failReads) {
            return DEVICE_I2C_ERROR;
        }
        Chip& chip = chips[address];
        for (int i = 0; i < length; i++) {
            data[i] = chip.registers[chip.current];
            chip.current = next(address, chip.current);
        }
        return DEVICE_OK;
    }

    // On 7 bits, as the Wire mock of tests/native.
    void setRegister(uint8_t address, uint16_t reg, uint8_t value) {
        chips[static_cast<uint16_t>(address << 1)].registers[reg] = value;
    }
    // A chip that is not made of registers.
    void attachDevice(uint8_t address, I2CDevice* device) {
        devices[static_cast<uint16_t>(address << 1)] = device;
    }
    void remove(uint8_t address) { chips.erase(static_cast<uint16_t>(address << 1)); }

    bool failReads = false;
    // What a chip keeps of a value written in a register. The value itself by default.
    std::function<uint8_t(uint8_t reg, uint8_t value)> stored;
    std::vector<Frame> frames;

   private:
    struct Chip {
        std::map<uint16_t, uint8_t> registers;  // 0 by default
        uint16_t current = 0;
    };
    static bool wide(uint16_t address) { return address == 0x29 << 1; }
    static uint16_t next(uint16_t address, uint16_t reg) {
        return wide(address) ? static_cast<uint16_t>(reg + 1) : static_cast<uint8_t>(reg + 1);
    }
    std::map<uint16_t, Chip> chips;
    std::map<uint16_t, I2CDevice*> devices;
};

}  // namespace codal
