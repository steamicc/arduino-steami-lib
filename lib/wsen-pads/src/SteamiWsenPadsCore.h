// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <SteamiI2cDevice.h>
#include <stddef.h>
#include <stdint.h>

#include "SteamiWsenPads_const.h"

// WSEN-PADS — Würth Elektronik barometric pressure + temperature sensor, I2C.
//
// This is the portable part: registers, conversion and state. The class of a sketch is
// SteamiWsenPads, on top of it.
class SteamiWsenPadsCore : private SteamiI2cDevice {
   public:
    explicit SteamiWsenPadsCore(SteamiI2cBus& bus, uint8_t address = WSEN_PADS_I2C_DEFAULT_ADDR)
        : SteamiI2cDevice(bus, address) {}

    // --- Lifecycle ---
    bool begin();
    uint8_t deviceId();
    void softReset();
    // Reloads the factory trimming. Returns false when the chip does not start again.
    bool reboot();
    // Continuous mode at this rate: see setContinuous().
    bool powerOn(uint8_t odr = ODR_1_HZ);
    void powerOff();

    // --- Reading ---
    // NAN when no sample arrives or on an I2C error.
    struct ReadResult {
        float pressure;     // hPa
        float temperature;  // °C, factory + user calibration applied
    };
    float pressureHpa();
    // Same reading in Pa and kPa (NAN on failure, like pressureHpa()).
    float pressurePa();
    float pressureKpa();
    float temperature();
    ReadResult read();

    // --- Status ---
    bool dataReady();
    bool pressureReady();
    bool temperatureReady();

    // --- Modes ---
    // `odr`: one of the ODR_* constants, ODR_POWER_DOWN excepted. The low-noise mode and the
    // low-pass filter are switched off unless asked. Returns false and changes nothing for an
    // unknown rate, or for the low-noise mode at 100 or 200 Hz, which the datasheet forbids;
    // returns false too when a transfer failed.
    bool setContinuous(uint8_t odr = ODR_1_HZ, bool lowNoise = false, bool lowPass = false,
                       bool lowPassStrong = false);
    // Non-blocking: poll dataReady() before reading. A sample left unread
    // before the call is dropped.
    void triggerOneShot(bool lowNoise = false);
    ReadResult readOneShot(bool lowNoise = false);

    // --- Calibration ---
    // One calibration at a time, gain * factory + offset:
    // setTemperatureOffset() sets the gain back to 1, calibrateTemperature()
    // replaces both. It returns false when measLow == measHigh and then
    // leaves the calibration as it was.
    void setTemperatureOffset(float offset);
    bool calibrateTemperature(float refLow, float measLow, float refHigh, float measHigh);

    // --- Driver-specific tuning ---
    // These methods keep the current rate: call them after setContinuous(),
    // which has its own arguments for both settings.
    // LOW_NOISE_EN is only valid when ODR is 1, 10, 25, 50 or 75 Hz, and only
    // changes in power-down — see the WSEN-PADS datasheet (rev. 1.5) §6.1.
    // enableLowNoise() returns false and changes nothing at 100 or 200 Hz.
    // Both stop the measures for the time of the change, and return false when
    // a transfer failed.
    void enableLowPass(bool strong = false);
    void disableLowPass();
    bool enableLowNoise();
    bool disableLowNoise();

   private:
    float _tempGain = 1.0f;    // user calibration gain
    float _tempOffset = 0.0f;  // user calibration offset, °C

    // I2C helpers
    bool isPresent();
    uint8_t readReg(uint8_t reg);
    bool readBlock(uint8_t reg, uint8_t* buf, size_t len);
    void writeReg(uint8_t reg, uint8_t value);

    // Boot helpers
    bool waitBoot(uint32_t timeoutMs = 20);
    void configureDefault();

    bool setLowNoise(bool enabled);
    void startOneShot();

    // Data path
    bool ensureData();
    bool waitForDataReady(uint32_t timeoutMs = 100);
    int32_t pressureRaw();     // returns INT32_MIN on failure
    int32_t temperatureRaw();  // returns INT32_MIN on failure
    ReadResult readSensorData();

    uint8_t status();

    static int32_t toSigned24(uint32_t value);
    static int32_t toSigned16(uint16_t value);
};
