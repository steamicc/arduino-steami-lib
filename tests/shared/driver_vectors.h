// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Runs the test cases shared with micropython-steami-lib (tests/vectors/<driver>.json) on a
// driver of this library. The cases come from a header written by scripts/driver_vectors.py.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "I2CDevice.h"

namespace driver_vectors {

struct Block {
    uint16_t reg;
    std::vector<uint8_t> bytes;
};

// text is nullptr for a number.
struct Arg {
    const char* name;
    double value;
    const char* text = nullptr;
};

// field is "" for a method that returns one value.
struct Value {
    const char* field;
    double value;
};

enum class Expect { SUCCESS, ERROR, VALUES, TEXT };

// call is nullptr for a step that changes the registers of the chip. text is what Expect::TEXT
// expects, or the text among the values; nullptr without a text.
struct Step {
    const char* call;
    std::vector<Arg> args;
    Expect expect;
    std::vector<Value> values;
    std::vector<Block> registers;
    const char* text = nullptr;
};

// The registers that a subcommand of the control register changes.
struct Effect {
    uint16_t command;
    std::vector<Block> blocks;
};

// The address of what the control register answers after a subcommand.
struct Answer {
    uint16_t command;
    uint16_t reg;
};

// A register of two bytes that runs a subcommand at its second byte. No such register without
// answers nor effects.
struct Control {
    uint16_t reg = 0;
    std::vector<Answer> answers;
    std::vector<Effect> effects;
};

// A write to `reg` changes `target` instead, such as the latch of an output.
struct WriteTo {
    uint16_t reg;
    uint16_t target;
};

// A register that gives the next bytes of a FIFO at each read. `level` counts the sets of `width`
// bytes, `status` is 1 while there are some. No FIFO when the width is 0.
struct Fifo {
    uint16_t reg = 0;
    uint8_t width = 0;
    uint16_t level = 0;
    uint16_t status = 0;
};

// differs is the issue that follows a known difference of this library, or nullptr. effects replace
// those of the driver for the same subcommands. A batch of the FIFO comes once the chip has given
// all the previous one.
struct Case {
    const char* name;
    std::vector<Block> registers;
    std::vector<Step> steps;
    std::vector<Block> after;
    const char* differs;
    std::vector<Effect> effects = {};
    std::vector<std::vector<uint8_t>> batches = {};
};

// The bits of a register that start a single measure when they are `value`, and become `then` once
// it is over. No such bits when the mask is 0.
struct OneShot {
    uint16_t reg;
    uint8_t mask;
    uint8_t value;
    uint8_t then;
};

struct Driver {
    uint8_t address;
    uint8_t autoIncrementBit;
    uint16_t addressMask;  // the bits of the register address that the chip uses
    OneShot oneShot;
    double tolerance;
    std::vector<Block> registers;
    std::vector<Case> cases;
    Control control = {};
    std::vector<WriteTo> writesTo = {};
    Fifo fifo = {};
    uint8_t addressSize = 1;  // bytes of a register address
};

// What a call gave. A reading is an error when all its values are NAN.
struct Result {
    bool known = true;
    bool error = false;
    std::vector<Value> values;
    std::string text;

    static Result success() { return {}; }
    static Result unknown() {
        Result r;
        r.known = false;
        return r;
    }
    static Result ok(bool done) {
        Result r;
        r.error = !done;
        return r;
    }
    static Result reading(std::vector<Value> values) {
        Result r;
        r.error = true;
        for (const Value& v : values) {
            r.error = r.error && isnan(v.value);
        }
        r.values = values;
        return r;
    }
    static Result value(double v) { return reading({{"", v}}); }
    static Result label(const std::string& text) {
        Result r;
        r.text = text;
        return r;
    }
};

inline bool hasArg(const Step& step, const char* name) {
    for (const Arg& a : step.args) {
        if (strcmp(a.name, name) == 0) {
            return true;
        }
    }
    return false;
}

// The arguments of a step, under their MicroPython names. One that is missing is NAN: the case
// then fails.
inline double arg(const Step& step, const char* name) {
    for (const Arg& a : step.args) {
        if (strcmp(a.name, name) == 0) {
            return a.value;
        }
    }
    return NAN;
}

inline const char* argText(const Step& step, const char* name) {
    for (const Arg& a : step.args) {
        if (strcmp(a.name, name) == 0) {
            return a.text;
        }
    }
    return nullptr;
}

// The calls that the driver made to the callbacks of the case, since the last step `events`.
inline std::vector<std::string> events;

inline Result takeEvents() {
    std::string text;
    for (const std::string& event : events) {
        text += (text.empty() ? "" : ", ") + event;
    }
    events.clear();
    return Result::label(text);
}

// A chip made of registers. As the real one, it gives the same register again when a read of
// several bytes does not set its auto-increment bit. A single measure is over at once: the bits
// that start it take the value of its end. A subcommand of the control register changes registers,
// or chooses what this register answers. A FIFO gives its batches one after the other.
class RegisterChip : public I2CDevice {
   public:
    explicit RegisterChip(const Driver& driver)
        : _bit(driver.autoIncrementBit),
          _mask(static_cast<uint16_t>(driver.addressMask & ~driver.autoIncrementBit)),
          _oneShot(driver.oneShot),
          _control(driver.control),
          _writesTo(driver.writesTo),
          _fifo(driver.fifo),
          _addressSize(driver.addressSize) {}

    void setBatches(const std::vector<std::vector<uint8_t>>& batches) {
        _batches = batches;
        countFifo();
    }

    void replaceEffects(const std::vector<Effect>& effects) {
        for (const Effect& effect : effects) {
            bool found = false;
            for (Effect& own : _control.effects) {
                if (own.command == effect.command) {
                    own = effect;
                    found = true;
                }
            }
            if (!found) {
                _control.effects.push_back(effect);
            }
        }
    }

    void set(const std::vector<Block>& blocks) {
        for (const Block& block : blocks) {
            for (size_t i = 0; i < block.bytes.size(); ++i) {
                _values[static_cast<uint16_t>(block.reg + i)] = block.bytes[i];
            }
        }
    }
    uint8_t get(uint16_t reg) { return _values[reg]; }

    uint8_t onWrite(const std::vector<uint8_t>& frame) override {
        if (frame.size() < _addressSize) {
            return 0;
        }
        uint16_t address = 0;
        for (size_t i = 0; i < _addressSize; ++i) {
            address = static_cast<uint16_t>((address << 8) | frame[i]);
        }
        _step = (_bit == 0 || (address & _bit) != 0) ? 1 : 0;
        _pointer = static_cast<uint16_t>(address & _mask);
        for (size_t i = _addressSize; i < frame.size(); ++i) {
            const uint16_t reg = static_cast<uint16_t>(_pointer + i - _addressSize);
            uint8_t value = frame[i];
            if (_oneShot.mask != 0 && reg == _oneShot.reg &&
                (value & _oneShot.mask) == _oneShot.value) {
                value = static_cast<uint8_t>((value & ~_oneShot.mask) | _oneShot.then);
            }
            _values[written(reg)] = value;
            if (hasControl() && reg == static_cast<uint16_t>(_control.reg + 1)) {
                runSubcommand();
            }
        }
        return 0;
    }
    std::vector<uint8_t> onRead(size_t quantity) override {
        if (_fifo.width != 0 && _pointer == _fifo.reg) {
            return readFifo(quantity);
        }
        const uint16_t first = answerOf(_pointer);
        std::vector<uint8_t> out;
        for (size_t i = 0; i < quantity; ++i) {
            out.push_back(_values[static_cast<uint16_t>(first + i * _step)]);
        }
        return out;
    }

   private:
    bool hasControl() const { return !_control.answers.empty() || !_control.effects.empty(); }
    uint16_t subcommand() {
        return static_cast<uint16_t>(_values[_control.reg] |
                                     (_values[static_cast<uint16_t>(_control.reg + 1)] << 8));
    }
    void runSubcommand() {
        const uint16_t command = subcommand();
        for (const Effect& effect : _control.effects) {
            if (effect.command == command) {
                set(effect.blocks);
            }
        }
    }
    uint16_t written(uint16_t reg) const {
        for (const WriteTo& item : _writesTo) {
            if (item.reg == reg) {
                return item.target;
            }
        }
        return reg;
    }
    void countFifo() {
        if (_fifo.width == 0) {
            return;
        }
        while (!_batches.empty() && _batches.front().empty()) {
            _batches.erase(_batches.begin());
        }
        const size_t sets = _batches.empty() ? 0 : _batches.front().size() / _fifo.width;
        _values[_fifo.level] = static_cast<uint8_t>(sets);
        _values[_fifo.status] = sets != 0 ? 1 : 0;
    }
    std::vector<uint8_t> readFifo(size_t quantity) {
        std::vector<uint8_t> out;
        if (!_batches.empty()) {
            std::vector<uint8_t>& batch = _batches.front();
            const size_t given = quantity < batch.size() ? quantity : batch.size();
            const auto end = batch.begin() + static_cast<std::ptrdiff_t>(given);
            out.assign(batch.begin(), end);
            batch.erase(batch.begin(), end);
        }
        out.resize(quantity, 0);
        countFifo();
        return out;
    }
    uint16_t answerOf(uint16_t reg) {
        if (hasControl() && reg == _control.reg) {
            for (const Answer& answer : _control.answers) {
                if (answer.command == subcommand()) {
                    return answer.reg;
                }
            }
        }
        return reg;
    }

    uint8_t _bit;
    uint16_t _mask;
    OneShot _oneShot;
    Control _control;
    std::vector<WriteTo> _writesTo;
    Fifo _fifo;
    uint8_t _addressSize;
    std::vector<std::vector<uint8_t>> _batches;
    uint16_t _pointer = 0;
    uint8_t _step = 1;
    std::map<uint16_t, uint8_t> _values;
};

inline std::string checkStep(const Step& step, const Result& got, double tolerance) {
    const std::string call = step.call;
    if (!got.known) {
        return call + ": call unknown to the test";
    }
    if (step.expect == Expect::ERROR) {
        return got.error ? "" : call + ": an error was expected";
    }
    if (got.error) {
        return call + ": unexpected error";
    }
    if (step.text != nullptr && got.text != step.text) {
        return call + ": expected \"" + step.text + "\", was \"" + got.text + "\"";
    }
    for (const Value& expected : step.values) {
        bool found = false;
        for (const Value& v : got.values) {
            if (strcmp(v.field, expected.field) != 0) {
                continue;
            }
            found = true;
            if (!(fabs(v.value - expected.value) <= tolerance)) {
                char text[96];
                snprintf(text, sizeof(text), ": expected %g, was %g", expected.value, v.value);
                return call + (expected.field[0] != '\0' ? " " : "") + expected.field + text;
            }
        }
        if (!found) {
            return call + ": no value " + expected.field;
        }
    }
    return "";
}

// Runs one case and returns what is wrong, or "". `call` is Result(const Step&).
template <class Call>
std::string run(const Driver& driver, const Case& c, RegisterChip& chip, Call call) {
    chip.set(driver.registers);
    chip.set(c.registers);
    chip.replaceEffects(c.effects);
    chip.setBatches(c.batches);
    events.clear();
    for (const Step& step : c.steps) {
        if (step.call == nullptr) {
            chip.set(step.registers);
            continue;
        }
        const Result got = strcmp(step.call, "events") == 0 ? takeEvents() : call(step);
        const std::string wrong = checkStep(step, got, driver.tolerance);
        if (!wrong.empty()) {
            return wrong;
        }
    }
    for (const Block& block : c.after) {
        for (size_t i = 0; i < block.bytes.size(); ++i) {
            const uint16_t reg = static_cast<uint16_t>(block.reg + i);
            if (chip.get(reg) != block.bytes[i]) {
                char text[64];
                snprintf(text, sizeof(text), "register 0x%02X: expected 0x%02X, was 0x%02X", reg,
                         block.bytes[i], chip.get(reg));
                return text;
            }
        }
    }
    return "";
}

}  // namespace driver_vectors
