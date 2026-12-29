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

    /// Resets the sensor and loads the default settings; also ends setContinuous().
    bool begin();
    uint16_t deviceId();
    void reset();
    void powerOff();
    void powerOn();
    void startRanging();
    void stopRanging();
    /// LONG sees farther; SHORT sees up to about 1.3 m but stands bright light better.
    enum class DistanceMode : uint8_t { SHORT, LONG };
    /// Measures without stopping, one distance every `periodMs`. Call it after begin().
    /// distanceMm() then waits for the next measure and never returns the same one twice.
    /// `budgetMs` is the time of one measure, longer is steadier and sees farther: 20, 33, 50,
    /// 100, 200, 500 or, in short mode only, 15. `periodMs` goes from `budgetMs` to 1000; 0 gives
    /// `budgetMs` + 5. Lasts until begin(), reset() or powerOff(). False when a transfer failed,
    /// or, changing nothing, for a wrong argument.
    bool setContinuous(uint16_t budgetMs = 100, uint16_t periodMs = 0,
                       DistanceMode mode = DistanceMode::LONG);
    /// setContinuous(33, 38, DistanceMode::SHORT): about 26 times per second, up to about 1.3 m,
    /// for a moving object.
    bool setFast();
    bool dataReady();
    /// Distance in millimetres; 0 when the measure is not valid (see rangeStatus()) or on a
    /// timeout (1 s; 2 s after setContinuous()).
    uint16_t distanceMm();
    /// The same in `value`; false when no measure came or a transfer failed. A measure that is not
    /// valid is true, with 0 in `value`.
    bool distanceMm(uint16_t& value);
    uint16_t read();
    /// Status of the last distanceMm(), numbered as in ST's driver: 0 valid, 1 sigma failed,
    /// 2 signal failed (no target or weak signal), 7 wrap-around, 255 unknown (no measure yet,
    /// or a timeout).
    uint8_t rangeStatus() const;

   private:
    uint8_t _rangeStatus = RANGE_STATUS_UNKNOWN;
    bool _continuous = false;                // setContinuous() is in force
    uint16_t _budgetMs = DEFAULT_BUDGET_MS;  // time of a measure with the current settings
    bool _running = false;                   // measuring without stopping, after setContinuous()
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
