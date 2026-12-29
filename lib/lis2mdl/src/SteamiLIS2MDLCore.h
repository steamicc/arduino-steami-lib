// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <SteamiI2cDevice.h>
#include <stdint.h>

#include "SteamiLIS2MDL_const.h"

struct Vec3i {
    int16_t x, y, z;
};
struct Vec3f {
    float x, y, z;
};

struct CalibrationQuality {
    float meanX, meanY, meanZ;
    float stdX, stdY, stdZ;
    float rMeanXY;
    float rStdXY;
    float anisotropyXY;
};

// Hard-iron offsets and soft-iron scales, in the setCalibrateStep() order.
struct MagCalibration {
    float xOff, yOff, zOff;
    float xScale, yScale, zScale;
};

using MagneticField = Vec3i;
using HwOffsets = Vec3i;
using MagneticFieldUt = Vec3f;
using CalibratedField = Vec3f;

struct ReadAll {
    MagneticField raw;
    MagneticFieldUt ut;
    CalibratedField cal;
    float tempC;
    uint8_t status;
};

// LIS2MDL — ST magnetometer, I2C.
//
// This is the portable part: registers, calibration, heading and state. The class of a sketch is
// SteamiLIS2MDL, on top of it.
class SteamiLIS2MDLCore : private SteamiI2cDevice {
   public:
    float xOff = 0.0f;
    float yOff = 0.0f;
    float zOff = 0.0f;
    float xScale = 1.0f;
    float yScale = 1.0f;
    float zScale = 1.0f;

    explicit SteamiLIS2MDLCore(SteamiI2cBus& bus, uint8_t address = LIS2MDL_I2C_ADDR,
                               int odrHz = 10, bool tempComp = true, bool lowPower = false,
                               bool drdyEnable = false);

    // Returns false, before any register is written, if the sensor is not detected or if the
    // odrHz of the constructor is not 10, 20, 50 or 100.
    bool begin();
    // setMode(), setOdr(), setContinuous() and powerOn() write nothing and return false for a
    // value they do not know. They also return false on a bus error.
    // "continuous", "single" or "idle" ("powerdown" is a synonym of "idle").
    bool setMode(const char* mode);
    // 10, 20, 50 or 100 Hz.
    bool setOdr(int hz);
    bool setContinuous(int hz = 10);
    void triggerOneShot();
    // {0, 0, 0} on a bus error or a data-ready timeout.
    MagneticField readOneShot();
    // Same measure; false on a bus error or a data-ready timeout (value is then {0, 0, 0}).
    bool readOneShot(MagneticField& value);
    void setLowPower(bool enabled);
    void setLowPass(bool enabled);
    void setOffsetCancellation(bool enabled, bool oneShot = false);
    void setBdu(bool enabled = true);
    void setEndianness(bool bigEndian);
    void useSpi4wire(bool enable);
    void setHeadingOffset(float deg);
    void setDeclination(float deg);
    void setHwOffsets(int16_t x, int16_t y, int16_t z);

    // Six output bytes in one I2C burst; {0, 0, 0} on a bus error or a data-ready timeout.
    MagneticField magneticField();
    // Same reading; false on a bus error or a data-ready timeout (value is then {0, 0, 0}).
    bool magneticField(MagneticField& value);
    MagneticField magneticFieldRaw();
    MagneticFieldUt magneticFieldUt();
    CalibratedField calibratedField();
    float magnitudeUt();
    uint8_t status();
    bool dataReady();
    uint8_t readIntSource();
    // 0 on a bus error or a data-ready timeout, which is also the value at 25 °C.
    int16_t readTemperatureRaw();
    // Same reading; false on a bus error or a data-ready timeout (value is then 0).
    bool readTemperatureRaw(int16_t& value);
    // Temperature in °C; NAN on a bus error or a data-ready timeout.
    float temperature();
    void setTemperatureOffset(float offset);
    // Former name of setTemperatureOffset() (#56), kept for the whole 1.x
    // series and removed in 2.0.0.
    [[deprecated("use setTemperatureOffset(); setTempOffset() goes away in 2.0.0")]]
    void setTempOffset(float offset);
    bool calibrateTemperature(float refLow, float measuredLow, float refHigh, float measuredHigh);
    uint8_t deviceId();
    HwOffsets readHwOffsets();
    void readRegisters(uint8_t startAddr, uint8_t length, uint8_t* buffer);
    ReadAll readAll();

    void setCalibrateStep(float xoff, float yoff, float zoff, float xscale, float yscale,
                          float zscale);
    // Min/max calibrations: true when the calibration was replaced, false when it was kept
    // (samples == 0 or a failed read).
    bool calibrateMinmax2d(uint16_t samples = 300, uint16_t delayMs = 20);
    bool calibrateMinmax3d(uint16_t samples = 600, uint16_t delayMs = 20);
    CalibratedField calibrateApply(float x, float y, float z);
    CalibrationQuality calibrateQuality(uint16_t samplesCheck = 200, uint16_t delayMs = 10);
    void calibrateReset();
    // Current offsets and scales, as read_calibration() in MicroPython.
    MagCalibration readCalibration() const;
    bool calibrateStep();
    // Smallest plausible range (max - min, i.e. 2 x scale) of one axis after a min/max
    // calibration, in LSB: about 30 uT at 1.5 mG/LSB. The Earth field spans about 2 x 300 LSB
    // per axis on a board turned in every direction; an unturned board only spans the noise.
    // Same threshold as SteamiConfig::MIN_MAGNETOMETER_RANGE_LSB.
    static constexpr float MIN_CALIBRATION_RANGE_LSB = 200.0f;
    // The first axis ('X', 'Y' or 'Z') whose range (2 x scale) is under
    // MIN_CALIBRATION_RANGE_LSB, or NaN: the board was not turned enough on it during the
    // calibration. '\0' when every axis is plausible. flat = true checks X and Y only, after
    // calibrateMinmax2d(), which leaves Z unchanged.
    char unturnedAxis(bool flat = false) const;

    void setHeadingFilter(float alpha);
    float headingFromVectors(float x, float y, float z, bool calibrated = true);
    float headingFlatOnly();
    // Tilt-compensated heading in [0, 360), clockwise from north, from a field triplet and an
    // ISM330DL acceleration in g (screen up and flat: about 0, 0, -1). Equals
    // headingFromVectors() when the board is flat. NAN when the acceleration is zero or NAN.
    // Needs a 3D calibration (calibrateMinmax3d()); valid up to about 60 degrees of tilt.
    float headingFromVectorsTilt(float x, float y, float z, float ax, float ay, float az,
                                 bool calibrated = true);
    // Reads the field, then the heading as headingFromVectorsTilt(); NAN on a bus error.
    float headingWithTiltCompensation(const Vec3f& accel);
    float headingWithTiltCompensation(Vec3f (*readAccel)());
    // "N", "NE", "E"... for an angle in degrees, negative or over 360 too; "" for NAN. Without an
    // angle, the one of headingFlatOnly().
    const char* directionLabel();
    const char* directionLabel(float angle);
    const char* getMode();
    void powerOff();
    // "continuous" or "single".
    bool powerOn(const char* mode = "continuous");
    void softReset(uint16_t waitMs = 10);
    void reboot(uint16_t waitMs = 10);
    bool isIdle();

   protected:
    // LSB to µT, without calibration.
    static MagneticFieldUt toUt(const MagneticField& raw);

   private:
    uint8_t _odrHz;  // 0 when the rate given to the constructor does not fit; begin() rejects it
    bool _tempComp;
    bool _lowPower;
    bool _drdyEnable;

    float _tempGain = 1.0f;
    float _tempOffset = 0.0f;
    float _tempBaseOffset = static_cast<float>(LIS2MDL_TEMP_OFFSET);

    float _headingOffsetDeg = 0.0f;
    float _declinationDeg = 0.0f;

    float _hfAlpha = 0.0f;
    float _hfCos = 0.0f;
    float _hfSin = 0.0f;

    static constexpr float MAG_LSB_TO_UT = 0.15f;

    void writeReg(uint8_t reg, uint8_t data);
    void write16(uint8_t regL, int16_t value);
    uint8_t readReg(uint8_t reg);
    int16_t read16(uint8_t reg);
    void endMeasurement();
    bool waitForData();
    bool ensureData();
    bool startOneShot();
    bool readField(MagneticField& value);
    int16_t toInt16(uint16_t v);
    float normalizeDeg(float a);
    bool sampleMinmax(uint16_t samples, uint16_t delayMs, float& xmin, float& xmax, float& ymin,
                      float& ymax, float& zmin, float& zmax);
    float applyHeadingOffsets(float angleDeg);
    float filterHeading(float angleDeg);
};