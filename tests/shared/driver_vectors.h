// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Runs the test cases shared with micropython-steami-lib (tests/vectors/<driver>.json) on a
// driver of this library. The cases come from a header written by scripts/driver_vectors.py.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "I2CDevice.h"

namespace driver_vectors {

struct Block {
    uint8_t reg;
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
    uint8_t reg;
};

// A register of two bytes that runs a subcommand at its second byte. No such register without
// answers nor effects.
struct Control {
    uint8_t reg = 0;
    std::vector<Answer> answers;
    std::vector<Effect> effects;
};

// differs is the issue that follows a known difference of this library, or nullptr. effects replace
// those of the driver for the same subcommands.
struct Case {
    const char* name;
    std::vector<Block> registers;
    std::vector<Step> steps;
    std::vector<Block> after;
    const char* differs;
    std::vector<Effect> effects = {};
};

// The bits of a register that start a single measure when they are `value`, and become `then` once
// it is over. No such bits when the mask is 0.
struct OneShot {
    uint8_t reg;
    uint8_t mask;
    uint8_t value;
    uint8_t then;
};

struct Driver {
    uint8_t address;
    uint8_t autoIncrementBit;
    uint8_t addressMask;  // the bits of the register address that the chip uses
    OneShot oneShot;
    double tolerance;
    std::vector<Block> registers;
    std::vector<Case> cases;
    Control control = {};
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

// A chip made of registers. As the real one, it gives the same register again when a read of
// several bytes does not set its auto-increment bit. A single measure is over at once: the bits
// that start it take the value of its end. A subcommand of the control register changes registers,
// or chooses what this register answers.
class RegisterChip : public I2CDevice {
   public:
    explicit RegisterChip(const Driver& driver)
        : _bit(driver.autoIncrementBit),
          _mask(static_cast<uint8_t>(driver.addressMask & ~driver.autoIncrementBit)),
          _oneShot(driver.oneShot),
          _control(driver.control) {}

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
                _values[static_cast<uint8_t>(block.reg + i)] = block.bytes[i];
            }
        }
    }
    uint8_t get(uint8_t reg) { return _values[reg]; }

    uint8_t onWrite(const std::vector<uint8_t>& frame) override {
        if (frame.empty()) {
            return 0;
        }
        _step = (_bit == 0 || (frame[0] & _bit) != 0) ? 1 : 0;
        _pointer = static_cast<uint8_t>(frame[0] & _mask);
        for (size_t i = 1; i < frame.size(); ++i) {
            const uint8_t reg = static_cast<uint8_t>(_pointer + i - 1);
            uint8_t value = frame[i];
            if (_oneShot.mask != 0 && reg == _oneShot.reg &&
                (value & _oneShot.mask) == _oneShot.value) {
                value = static_cast<uint8_t>((value & ~_oneShot.mask) | _oneShot.then);
            }
            _values[reg] = value;
            if (hasControl() && reg == static_cast<uint8_t>(_control.reg + 1)) {
                runSubcommand();
            }
        }
        return 0;
    }
    std::vector<uint8_t> onRead(size_t quantity) override {
        const uint8_t first = answerOf(_pointer);
        std::vector<uint8_t> out;
        for (size_t i = 0; i < quantity; ++i) {
            out.push_back(_values[static_cast<uint8_t>(first + i * _step)]);
        }
        return out;
    }

   private:
    bool hasControl() const { return !_control.answers.empty() || !_control.effects.empty(); }
    uint16_t subcommand() {
        return static_cast<uint16_t>(_values[_control.reg] |
                                     (_values[static_cast<uint8_t>(_control.reg + 1)] << 8));
    }
    void runSubcommand() {
        const uint16_t command = subcommand();
        for (const Effect& effect : _control.effects) {
            if (effect.command == command) {
                set(effect.blocks);
            }
        }
    }
    uint8_t answerOf(uint8_t reg) {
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
    uint8_t _mask;
    OneShot _oneShot;
    Control _control;
    uint8_t _pointer = 0;
    uint8_t _step = 1;
    std::map<uint8_t, uint8_t> _values;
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
    for (const Step& step : c.steps) {
        if (step.call == nullptr) {
            chip.set(step.registers);
            continue;
        }
        const std::string wrong = checkStep(step, call(step), driver.tolerance);
        if (!wrong.empty()) {
            return wrong;
        }
    }
    for (const Block& block : c.after) {
        for (size_t i = 0; i < block.bytes.size(); ++i) {
            const uint8_t reg = static_cast<uint8_t>(block.reg + i);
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
