// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <SteamiI2cDevice.h>
#include <stddef.h>
#include <stdint.h>

#include "SteamiVL53L1X_const.h"

// VL53L1X — STMicroelectronics time-of-flight distance sensor, I2C.
//
// This is the portable part: registers, settings and state. The class of a sketch is SteamiVL53L1X,
// on top of it. Its registers have 16-bit addresses: it builds its own frames.
class SteamiVL53L1XCore : private SteamiI2cDevice {
   public:
    explicit SteamiVL53L1XCore(SteamiI2cBus& bus, uint8_t address = VL53L1X_I2C_DEFAULT_ADDR)
        : SteamiI2cDevice(bus, address) {}

    /// Resets the sensor and loads the default settings; also ends setFast().
    bool begin();
    uint16_t deviceId();
    void reset();
    void powerOff();
    void powerOn();
    void startRanging();
    void stopRanging();
    /// Measures about 26 times per second, up to about 1.3 m, for a moving object. Call it after
    /// begin(). distanceMm() then waits for the next measure, about 40 ms, and never returns the
    /// same one twice. Lasts until begin(), reset() or powerOff(). False when a transfer failed.
    bool setFast();
    bool dataReady();
    /// Distance in millimetres; 0 when the measure is not valid (see rangeStatus()) or on a
    /// timeout (1 s; 2 s after setFast()).
    uint16_t distanceMm();
    uint16_t read();
    /// Status of the last distanceMm(), numbered as in ST's driver: 0 valid, 1 sigma failed,
    /// 2 signal failed (no target or weak signal), 7 wrap-around, 255 unknown (no measure yet,
    /// or a timeout).
    uint8_t rangeStatus() const;

   private:
    uint8_t _rangeStatus = RANGE_STATUS_UNKNOWN;
    bool _fast = false;     // setFast() is in force
    bool _running = false;  // measuring without stopping, after setFast()
    static const uint8_t DEFAULT_CONFIG[];

    // The bool results are false when a transfer failed.
    bool writeReg(uint16_t reg, uint8_t value);
    void writeReg16(uint16_t reg, uint16_t value);
    bool writeRegBytes(uint16_t reg, const uint8_t* data, size_t len);
    // All or nothing: on false, `buf` holds zeros.
    bool readRegs(uint16_t reg, uint8_t* buf, size_t len);
    uint8_t readReg(uint16_t reg);
    uint16_t readReg16(uint16_t reg);
    bool clearInterrupt();
    bool ensureData();
    bool waitForNextMeasure();
};
