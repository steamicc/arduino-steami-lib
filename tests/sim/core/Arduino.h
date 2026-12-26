// SPDX-License-Identifier: GPL-3.0-or-later

// Arduino core of the sim environment: the host core of tests/native/helpers, plus what a sketch
// has and the native tests do without. Time stays simulated: only delay() moves it.

#pragma once

#include_next <Arduino.h>

inline uint32_t micros() {
    return millis() * 1000;
}

// Serial, always open, on the standard output.
class SimSerial : public Print {
   public:
    using Print::write;
    void begin(uint32_t) {}
    explicit operator bool() const { return true; }
    size_t write(uint8_t c) override;
};

extern SimSerial Serial;
