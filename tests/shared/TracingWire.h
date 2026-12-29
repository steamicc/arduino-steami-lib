// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <Wire.h>

// Passes every transaction on to a real I2C bus, and keeps its result and duration in memory. A
// driver built on it runs unchanged; nothing is printed before print(), to keep the timings.
//
// It is never started: its own pins stay unused.
class TracingWire : public TwoWire {
   public:
    using TwoWire::beginTransmission;
    using TwoWire::endTransmission;
    using TwoWire::requestFrom;
    using TwoWire::write;

    // A function gives the bus, so that this object can be global.
    explicit TracingWire(TwoWire& (*bus)()) : _bus(bus) {}

    void beginTransmission(uint8_t address) override {
        _frameLength = 0;
        _bus().beginTransmission(address);
    }
    size_t write(uint8_t value) override { return write(&value, 1); }
    size_t write(const uint8_t* data, size_t length) override {
        if (_frameLength == 0 && length > 0) {
            _command = data[0];
        }
        _frameLength += length;
        return _bus().write(data, length);
    }
    uint8_t endTransmission() override { return endTransmission(true); }
    uint8_t endTransmission(bool stop) override {
        const uint32_t start = millis();
        const uint8_t result = _bus().endTransmission(stop);
        add({start, elapsed(start), _command, false, static_cast<uint16_t>(_frameLength), result});
        return result;
    }
    size_t requestFrom(uint8_t address, size_t length) override {
        return requestFrom(address, length, true);
    }
    size_t requestFrom(uint8_t address, size_t length, bool stop) override {
        const uint32_t start = millis();
        const size_t got = _bus().requestFrom(address, length, stop);
        const uint8_t first = got > 0 ? static_cast<uint8_t>(_bus().peek()) : 0;
        add({start, elapsed(start), _command, true, static_cast<uint16_t>(got), first});
        return got;
    }
    int available() override { return _bus().available(); }
    int read() override { return _bus().read(); }
    int peek() override { return _bus().peek(); }

    void clear() {
        _count = 0;
        _dropped = 0;
    }

    // One line for each transaction since the last clear(), then forgets them.
    void print(const char* title) {
        const uint32_t origin = _count > 0 ? _steps[0].start : 0;
        Serial.printf("TRACE %s: %u transactions, %u not kept\n", title,
                      static_cast<unsigned>(_count + _dropped), static_cast<unsigned>(_dropped));
        for (size_t i = 0; i < _count; ++i) {
            const Step& step = _steps[i];
            Serial.printf("TRACE  +%lu ms ", static_cast<unsigned long>(step.start - origin));
            printName(step.command);
            if (!step.isRead) {
                Serial.printf(" send %u bytes: %s (%u)", step.length,
                              step.value == 0 ? "ok" : "REFUSED", step.value);
            } else if (step.length == 0) {
                Serial.print(" read: LOST");
            } else {
                Serial.printf(" read: 0x%02X", step.value);
            }
            Serial.printf(", %u ms\n", step.duration);
        }
        Serial.flush();
        clear();
    }

   private:
    struct Step {
        uint32_t start;
        uint16_t duration;
        uint8_t command;
        bool isRead;
        uint16_t length;  // bytes sent, or received
        uint8_t value;    // result of endTransmission(), or first byte received
    };
    static constexpr size_t kMaxSteps = 600;

    static uint16_t elapsed(uint32_t start) { return static_cast<uint16_t>(millis() - start); }

    void add(const Step& step) {
        if (_count < kMaxSteps) {
            _steps[_count++] = step;
        } else {
            _dropped++;
        }
    }

    static void printName(uint8_t command) {
        switch (command) {
            case 0x80:
                Serial.print("STATUS");
                break;
            case 0x81:
                Serial.print("ERROR");
                break;
            case 0x30:
                Serial.print("WRITE_CONFIG");
                break;
            case 0x31:
                Serial.print("READ_CONFIG");
                break;
            case 0x32:
                Serial.print("CLEAR_CONFIG");
                break;
            default:
                Serial.printf("0x%02X", command);
        }
    }

    TwoWire& (*_bus)();
    uint8_t _command = 0;
    size_t _frameLength = 0;
    Step _steps[kMaxSteps];
    size_t _count = 0;
    size_t _dropped = 0;
};
