// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>

// Host-side stand-in for the Arduino `String` class, backed by
// std::string. Only the subset used by the drivers is provided; extend it
// when a driver starts relying on another method.
class String {
   public:
    String() = default;
    String(const char* text)
        : _s(text != nullptr ? text : "") {}  // NOLINT(google-explicit-constructor): as on Arduino
    String(const std::string& text)
        : _s(text) {}  // NOLINT(google-explicit-constructor): as on Arduino
    explicit String(char c) : _s(1, c) {}
    explicit String(int value) : _s(std::to_string(value)) {}
    explicit String(unsigned int value) : _s(std::to_string(value)) {}
    explicit String(long value) : _s(std::to_string(value)) {}
    explicit String(unsigned long value) : _s(std::to_string(value)) {}

    // Same text as dtostrf() of the STM32 Arduino core 3.1.0, see formatDouble().
    String(float value, unsigned int decimals) { formatDouble(value, decimals); }
    String(double value, unsigned int decimals) { formatDouble(value, decimals); }

    const char* c_str() const { return _s.c_str(); }
    unsigned int length() const { return static_cast<unsigned int>(_s.size()); }
    char operator[](unsigned int index) const { return index < _s.size() ? _s[index] : '\0'; }

    bool endsWith(const String& suffix) const {
        return _s.size() >= suffix._s.size() &&
               _s.compare(_s.size() - suffix._s.size(), suffix._s.size(), suffix._s) == 0;
    }

    void remove(unsigned int index) {
        if (index < _s.size()) {
            _s.erase(index);
        }
    }

    void remove(unsigned int index, unsigned int count) {
        if (index < _s.size()) {
            _s.erase(index, count);
        }
    }

    String substring(unsigned int from) const { return substring(from, length()); }

    String substring(unsigned int from, unsigned int to) const {
        if (from > to) {
            std::swap(from, to);
        }
        if (from >= _s.size()) {
            return String();
        }
        return String(_s.substr(from, to - from));
    }

    String& operator+=(const String& other) {
        _s += other._s;
        return *this;
    }
    String& operator+=(const char* text) {
        _s += (text != nullptr ? text : "");
        return *this;
    }
    String& operator+=(char c) {
        _s += c;
        return *this;
    }

    bool operator==(const String& other) const { return _s == other._s; }
    bool operator!=(const String& other) const { return _s != other._s; }
    bool operator==(const char* text) const { return _s == (text != nullptr ? text : ""); }
    bool operator!=(const char* text) const { return !(*this == text); }

   private:
    // The double to integer conversions of the Cortex-M: they saturate, and NaN gives 0. On the
    // computer, an out of range conversion is undefined.
    static uint32_t toUint32(double value) {
        if (!(value > 0.0)) {
            return 0;
        }
        return value >= 4294967295.0 ? UINT32_MAX : static_cast<uint32_t>(value);
    }

    // The core does not call printf("%f"): it adds half of the last decimal, then cuts. So a tie
    // is rounded up (1/128 gives 0.007813, printf 0.007812), -0.0 has no sign, NaN is written 0,
    // and from 2^31 the text is wrong: the integer part is printed as a signed 32-bit integer.
    void formatDouble(double value, unsigned int decimals) {
        const bool negative = value < 0.0;
        if (negative) {
            value = -value;
        }
        double rounding = 0.5;
        double decade = 1.0;
        for (unsigned int i = 0; i < decimals; ++i) {
            rounding /= 10.0;
            decade *= 10.0;
        }
        value += rounding;

        const uint32_t whole = toUint32(value);
        _s = negative ? "-" : "";
        _s += std::to_string(static_cast<int32_t>(whole));
        if (decimals > 0) {
            const uint32_t fraction =
                std::min<uint32_t>(toUint32((value - whole) * decade), INT32_MAX);
            const std::string digits = std::to_string(fraction);
            _s += ".";
            if (digits.size() < decimals) {
                _s.append(decimals - digits.size(), '0');
            }
            _s += digits;
        }
    }

    std::string _s;
};
