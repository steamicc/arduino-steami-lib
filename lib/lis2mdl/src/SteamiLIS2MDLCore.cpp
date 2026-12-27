// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiLIS2MDLCore.h"

#include <SteamiTime.h>
#include <math.h>
#include <string.h>

namespace {

// Mean and standard deviation of a series, without keeping its values (Welford).
class RunningStats {
   public:
    void add(float value) {
        _count++;
        const float delta = value - _mean;
        _mean += delta / _count;
        _squares += delta * (value - _mean);
    }
    float mean() const { return _mean; }
    float deviation() const { return sqrtf(_squares / _count); }

   private:
    float _count = 0.0f;
    float _mean = 0.0f;
    float _squares = 0.0f;
};

}  // namespace

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#ifndef radians
#define radians(deg) ((deg) * M_PI / 180.0f)
#endif
#ifndef degrees
#define degrees(rad) ((rad) * 180.0f / M_PI)
#endif

SteamiLIS2MDLCore::SteamiLIS2MDLCore(SteamiI2cBus& bus, uint8_t address, int odrHz, bool tempComp,
                                     bool lowPower, bool drdyEnable)
    : SteamiI2cDevice(bus, address),
      _odrHz(odrHz >= 0 && odrHz <= UINT8_MAX ? static_cast<uint8_t>(odrHz) : 0),
      _tempComp(tempComp),
      _lowPower(lowPower),
      _drdyEnable(drdyEnable) {}

bool SteamiLIS2MDLCore::begin() {
    if (deviceId() != LIS2MDL_WHO_AM_I_VAL) {
        return false;
    }

    uint8_t odrBits;
    switch (_odrHz) {
        case 10:
            odrBits = 0b00;
            break;
        case 20:
            odrBits = 0b01;
            break;
        case 50:
            odrBits = 0b10;
            break;
        case 100:
            odrBits = 0b11;
            break;
        default:
            return false;
    }

    endMeasurement();
    writeReg(LIS2MDL_CFG_REG_A, 0x20);
    steamiSleepMs(10);

    uint8_t comp = _tempComp ? 1 : 0;
    uint8_t lp = _lowPower ? 1 : 0;
    uint8_t cfgA = (comp << 7) | (lp << 4) | (odrBits << 2);
    writeReg(LIS2MDL_CFG_REG_A, cfgA);

    writeReg(LIS2MDL_CFG_REG_B, 0x00);

    uint8_t cfgC = 0x10 | (_drdyEnable ? 0x01 : 0x00);
    writeReg(LIS2MDL_CFG_REG_C, cfgC);

    return true;
}

//--------------------------------------------------------
// -------------------- SET functions --------------------
//--------------------------------------------------------

bool SteamiLIS2MDLCore::setMode(const char* mode) {
    // "idle" is the name getMode() returns and MicroPython set_mode() takes; "powerdown" is
    // its former Arduino spelling, kept as a synonym.
    if (mode == nullptr) {
        return false;
    }
    uint8_t md;
    if (strcmp(mode, "continuous") == 0) {
        md = 0b00;
    } else if (strcmp(mode, "single") == 0) {
        md = 0b01;
    } else if (strcmp(mode, "idle") == 0 || strcmp(mode, "powerdown") == 0) {
        md = 0b11;
    } else {
        return false;
    }

    uint8_t reg = readReg(LIS2MDL_CFG_REG_A);
    reg = (reg & ~0b11) | md;
    writeReg(LIS2MDL_CFG_REG_A, reg);
    return true;
}

bool SteamiLIS2MDLCore::setOdr(int hz) {
    uint8_t odrBits;
    switch (hz) {
        case 10:
            odrBits = 0b00;
            break;
        case 20:
            odrBits = 0b01;
            break;
        case 50:
            odrBits = 0b10;
            break;
        case 100:
            odrBits = 0b11;
            break;
        default:
            return false;
    }

    uint8_t reg = readReg(LIS2MDL_CFG_REG_A);
    reg = (reg & ~(0b11 << 2)) | (odrBits << 2);
    writeReg(LIS2MDL_CFG_REG_A, reg);
    return true;
}

bool SteamiLIS2MDLCore::setContinuous(int hz) {
    return setOdr(hz) && setMode("continuous");
}

void SteamiLIS2MDLCore::triggerOneShot() {
    setMode("single");
}

MagneticField SteamiLIS2MDLCore::readOneShot() {
    triggerOneShot();
    for (int i = 0; i < 50; i++) {
        if (dataReady())
            return magneticField();
        steamiSleepMs(2);
    }
    return {0, 0, 0};
}

void SteamiLIS2MDLCore::setLowPower(bool enabled) {
    uint8_t reg = readReg(LIS2MDL_CFG_REG_A);
    if (enabled) {
        reg |= 1 << 4;
    } else {
        reg &= ~(1 << 4);
    }
    writeReg(LIS2MDL_CFG_REG_A, reg);
}

void SteamiLIS2MDLCore::setLowPass(bool enabled) {
    uint8_t reg = readReg(LIS2MDL_CFG_REG_B);
    if (enabled) {
        reg |= 1 << 0;
    } else {
        reg &= ~(1 << 0);
    }
    writeReg(LIS2MDL_CFG_REG_B, reg);
}

void SteamiLIS2MDLCore::setOffsetCancellation(bool enabled, bool oneShot) {
    // OFF_CANC (bit1), OFF_CANC_ONE_SHOT (bit4)
    uint8_t reg = readReg(LIS2MDL_CFG_REG_B);
    if (enabled) {
        reg |= 1 << 1;
    } else {
        reg &= ~(1 << 1);
    }
    if (oneShot) {
        reg |= 1 << 4;
    } else {
        reg &= ~(1 << 4);
    }
    writeReg(LIS2MDL_CFG_REG_B, reg);
}

void SteamiLIS2MDLCore::setBdu(bool enabled) {
    uint8_t reg = readReg(LIS2MDL_CFG_REG_C);
    if (enabled) {
        reg |= 1 << 4;
    } else {
        reg &= ~(1 << 4);
    }
    writeReg(LIS2MDL_CFG_REG_C, reg);
}

void SteamiLIS2MDLCore::setEndianness(bool bigEndian) {
    uint8_t reg = readReg(LIS2MDL_CFG_REG_C);
    if (bigEndian) {
        reg |= 1 << 3;
    } else {
        reg &= ~(1 << 3);
    }
    writeReg(LIS2MDL_CFG_REG_C, reg);
}

void SteamiLIS2MDLCore::useSpi4wire(bool enable) {
    uint8_t reg = readReg(LIS2MDL_CFG_REG_C);
    if (enable) {
        reg |= 1 << 2;
    } else {
        reg &= ~(1 << 2);
    }
    writeReg(LIS2MDL_CFG_REG_C, reg);
}

void SteamiLIS2MDLCore::setHeadingOffset(float deg) {
    _headingOffsetDeg = deg;
}

void SteamiLIS2MDLCore::setDeclination(float deg) {
    _declinationDeg = deg;
}

void SteamiLIS2MDLCore::writeReg(uint8_t reg, uint8_t data) {
    i2cWrite(reg, &data, 1);
}

void SteamiLIS2MDLCore::write16(uint8_t regL, int16_t value) {
    const uint8_t data[2] = {static_cast<uint8_t>(value & 0xFF),
                             static_cast<uint8_t>((value >> 8) & 0xFF)};
    i2cWrite(regL, data, sizeof(data));
}

void SteamiLIS2MDLCore::setHwOffsets(int16_t x, int16_t y, int16_t z) {
    write16(LIS2MDL_OFFSET_X_REG_L, x);
    write16(LIS2MDL_OFFSET_Y_REG_L, y);
    write16(LIS2MDL_OFFSET_Z_REG_L, z);
}

//--------------------------------------------------------
// -------------------- READ functions --------------------
//--------------------------------------------------------

void SteamiLIS2MDLCore::endMeasurement() {
    // A soft reset during a measurement makes the next temperature wrong, up to 280 C on a board.
    // Go idle and leave the measurement in progress the time to end.
    if (!isIdle()) {
        setMode("idle");
        steamiSleepMs(10);
    }
}

bool SteamiLIS2MDLCore::ensureData() {
    // Trigger a single conversion if the sensor is in idle mode.
    if (isIdle()) {
        setMode("single");
        for (int i = 0; i < 50; i++) {
            if (dataReady())
                return true;
            steamiSleepMs(2);
        }
        return false;
    }
    return true;
}

MagneticField SteamiLIS2MDLCore::magneticFieldRaw() {
    // Reads the raw magnetic field (LSB). Same as magnetic_field(), but more explicit.
    return magneticField();
}

uint8_t SteamiLIS2MDLCore::status() {
    return readReg(LIS2MDL_STATUS_REG);
}

bool SteamiLIS2MDLCore::dataReady() {
    // True if a new XYZ triplet is ready (Zyxda bit).
    return (status() & (1 << 3)) != 0;
}

uint8_t SteamiLIS2MDLCore::readIntSource() {
    // Reads INT_SOURCE_REG (0x64): source of the interrupt.
    return readReg(LIS2MDL_INT_SOURCE_REG);
}

uint8_t SteamiLIS2MDLCore::readReg(uint8_t reg) {
    uint8_t value = 0;
    i2cRead(reg, &value, 1);
    return value;
}

MagneticFieldUt SteamiLIS2MDLCore::toUt(const MagneticField& raw) {
    return {raw.x * MAG_LSB_TO_UT, raw.y * MAG_LSB_TO_UT, raw.z * MAG_LSB_TO_UT};
}

MagneticFieldUt SteamiLIS2MDLCore::magneticFieldUt() {
    // Reads the magnetic field in µT, uncalibrated (simple conversion from LSB). NAN on a bus
    // error.
    MagneticField raw;
    if (!magneticField(raw)) {
        return {NAN, NAN, NAN};
    }
    return toUt(raw);
}

CalibratedField SteamiLIS2MDLCore::calibratedField() {
    // Reads the calibrated field (offset/scale per axis), normalized (unitless, ~circle in XY).
    // NAN on a bus error.
    MagneticField raw;
    if (!magneticField(raw)) {
        return {NAN, NAN, NAN};
    }
    CalibratedField f;
    f.x = (raw.x - xOff) / (xScale != 0 ? xScale : 1.0f);
    f.y = (raw.y - yOff) / (yScale != 0 ? yScale : 1.0f);
    f.z = (raw.z - zOff) / (zScale != 0 ? zScale : 1.0f);
    return f;
}

float SteamiLIS2MDLCore::magnitudeUt() {
    // Total magnetic field strength (µT). NAN on a bus error.
    MagneticFieldUt f = magneticFieldUt();
    return sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
}

int16_t SteamiLIS2MDLCore::toInt16(uint16_t v) {
    // Convert an unsigned 16-bit value to a signed 16-bit value.
    return (v & 0x8000) ? (int16_t)(v - 0x10000) : (int16_t)v;
}

MagneticField SteamiLIS2MDLCore::magneticField() {
    // Read the raw magnetic field data (X, Y, Z) from the sensor; {0, 0, 0} on failure.
    MagneticField f;
    magneticField(f);
    return f;
}

bool SteamiLIS2MDLCore::magneticField(MagneticField& value) {
    // X, Y and Z in one burst from OUTX_L (the address auto-increments), with BDU set by
    // begin(): one transaction on the shared bus, and a bus error or a data-ready timeout is
    // reported instead of being read as a plausible field.
    value = {0, 0, 0};
    uint8_t buf[6];
    if (!ensureData() || !i2cRead(LIS2MDL_OUTX_L_REG, buf, sizeof(buf))) {
        return false;
    }
    value.x = toInt16(buf[0] | ((uint16_t)buf[1] << 8));
    value.y = toInt16(buf[2] | ((uint16_t)buf[3] << 8));
    value.z = toInt16(buf[4] | ((uint16_t)buf[5] << 8));
    return true;
}

int16_t SteamiLIS2MDLCore::readTemperatureRaw() {
    // Reads the raw temperature (LSB), 8 LSB/°C, absolute offset not guaranteed.
    ensureData();
    uint16_t lo = readReg(LIS2MDL_TEMP_OUT_L_REG);
    uint16_t hi = readReg(LIS2MDL_TEMP_OUT_H_REG);
    return toInt16((hi << 8) | lo);
}

float SteamiLIS2MDLCore::temperature() {
    /* Temperature in °C (8 LSB/°C + empirical offset).

        The LIS2MDL temperature sensor has no guaranteed absolute zero
        point (see datasheet Table 4).  The offset defaults to 25 °C
        based on empirical observation (confirmed by Zephyr RTOS
        PR #35912).  Use ``setTemperatureOffset()`` or ``calibrateTemperature()``
        to calibrate against a reference thermometer.
        */
    // TEMP_OUT_L and TEMP_OUT_H in one burst: a bus error or a data-ready timeout gives NAN, as
    // the other temperature drivers do, instead of the 25 C base of a register read as 0. The
    // MicroPython driver raises OSError.
    uint8_t buf[2];
    if (!ensureData() || !i2cRead(LIS2MDL_TEMP_OUT_L_REG, buf, sizeof(buf))) {
        return NAN;
    }
    const int16_t raw = toInt16(buf[0] | ((uint16_t)buf[1] << 8));
    float factory = _tempBaseOffset + static_cast<float>(raw) / LIS2MDL_TEMP_SENSITIVITY;
    return _tempGain * factory + _tempOffset;
}

void SteamiLIS2MDLCore::setTemperatureOffset(float offset) {
    /*Set a temperature offset in °C (gain is reset to 1.0).

        Replaces any two-point correction set by calibrateTemperature().

        Args:
            offset: offset value in degrees Celsius.*/
    _tempGain = 1.0f;
    _tempOffset = offset;
}

void SteamiLIS2MDLCore::setTempOffset(float offset) {
    // Alias of setTemperatureOffset(), the name shared by every
    // temperature-capable driver (see CONTRIBUTING.md).
    setTemperatureOffset(offset);
}

bool SteamiLIS2MDLCore::calibrateTemperature(float refLow, float measuredLow, float refHigh,
                                             float measuredHigh) {
    /*Two-point calibration from reference measurements.

        Computes gain and offset so that the sensor reading is adjusted
        to match reference values at two temperature points.

        Args:
            ref_low: reference temperature at the low point (°C).
            measured_low: sensor reading at the low point (°C).
            ref_high: reference temperature at the high point (°C).
            measured_high: sensor reading at the high point (°C).*/
    float delta = measuredHigh - measuredLow;
    if (delta == 0.0f)
        return false;
    _tempGain = (refHigh - refLow) / delta;
    _tempOffset = refLow - _tempGain * measuredLow;
    return true;
}

uint8_t SteamiLIS2MDLCore::deviceId() {
    // Reads WHO_AM_I (should be 0x40).
    return readReg(LIS2MDL_WHO_AM_I);
}

int16_t SteamiLIS2MDLCore::read16(uint8_t reg) {
    // Reads a signed 16-bit value from a _L (LSB) register.
    uint16_t lo = readReg(reg);
    uint16_t hi = readReg(reg + 1);
    return toInt16((hi << 8) | lo);
}

HwOffsets SteamiLIS2MDLCore::readHwOffsets() {
    // Reads the hardware offsets (OFFSET_* registers).
    HwOffsets o;
    o.x = read16(LIS2MDL_OFFSET_X_REG_L);
    o.y = read16(LIS2MDL_OFFSET_Y_REG_L);
    o.z = read16(LIS2MDL_OFFSET_Z_REG_L);
    return o;
}

void SteamiLIS2MDLCore::readRegisters(uint8_t startAddr, uint8_t length, uint8_t* buffer) {
    // Dump of consecutive registers (useful for debugging).
    i2cRead(startAddr, buffer, length);
}

ReadAll SteamiLIS2MDLCore::readAll() {
    // Grouped reading useful for debug & logs.
    ReadAll r;
    r.raw = magneticFieldRaw();
    r.ut = magneticFieldUt();
    r.cal = calibratedField();
    r.tempC = temperature();
    r.status = status();
    return r;
}

bool SteamiLIS2MDLCore::isIdle() {
    return (readReg(LIS2MDL_CFG_REG_A) & 0b11) == 0b11;
}

//--------------------------------------------------------
// -------------------- CALIBRATIONS ---------------------
//--------------------------------------------------------

void SteamiLIS2MDLCore::setCalibrateStep(float xoff, float yoff, float zoff, float xscale,
                                         float yscale, float zscale) {
    // Set the calibration offsets and scales manually.
    xOff = xoff;
    yOff = yoff;
    zOff = zoff;
    xScale = xscale;
    yScale = yscale;
    zScale = zscale;
}

bool SteamiLIS2MDLCore::calibrateMinmax2d(uint16_t samples, uint16_t delayMs) {
    /*MIN/MAX calibration while flat (XY only).
        Slowly rotate the board FLAT during acquisition.
        Updates x_off, y_off, x_scale, y_scale (leaves Z unchanged).
        All or nothing: false, with the calibration unchanged, when samples is 0 or a read
        fails (MicroPython raises OSError out of the loop at the same point).*/

    float xmin, xmax, ymin, ymax, zmin, zmax;
    if (!sampleMinmax(samples, delayMs, xmin, xmax, ymin, ymax, zmin, zmax)) {
        return false;
    }

    xOff = (xmin + xmax) / 2.0f;
    yOff = (ymin + ymax) / 2.0f;
    xScale = (xmax - xmin) / 2.0f != 0.0f ? (xmax - xmin) / 2.0f : 1.0f;
    yScale = (ymax - ymin) / 2.0f != 0.0f ? (ymax - ymin) / 2.0f : 1.0f;

    float avg = (xScale + yScale) / 2.0f;
    xScale = (xScale != 0.0f) ? avg : 1.0f;
    yScale = (yScale != 0.0f) ? avg : 1.0f;
    return true;
}

bool SteamiLIS2MDLCore::calibrateMinmax3d(uint16_t samples, uint16_t delayMs) {
    /*MIN/MAX calibration on 3 axes (rotate the board in ALL directions).
        Updates offsets + scales for X, Y, Z.
        All or nothing: false, with the calibration unchanged, when samples is 0 or a read
        fails (MicroPython raises OSError out of the loop at the same point).*/

    float xmin, xmax, ymin, ymax, zmin, zmax;
    if (!sampleMinmax(samples, delayMs, xmin, xmax, ymin, ymax, zmin, zmax)) {
        return false;
    }

    xOff = (xmin + xmax) / 2.0f;
    yOff = (ymin + ymax) / 2.0f;
    zOff = (zmin + zmax) / 2.0f;
    xScale = (xmax - xmin) / 2.0f != 0.0f ? (xmax - xmin) / 2.0f : 1.0f;
    yScale = (ymax - ymin) / 2.0f != 0.0f ? (ymax - ymin) / 2.0f : 1.0f;
    zScale = (zmax - zmin) / 2.0f != 0.0f ? (zmax - zmin) / 2.0f : 1.0f;
    return true;
}

bool SteamiLIS2MDLCore::sampleMinmax(uint16_t samples, uint16_t delayMs, float& xmin, float& xmax,
                                     float& ymin, float& ymax, float& zmin, float& zmax) {
    // Min/max of `samples` raw readings. Stops at the first failed read: a calibration
    // computed from the samples that happened to succeed could rest on a single one.
    if (samples == 0) {
        return false;
    }
    xmin = ymin = zmin = 1e9f;
    xmax = ymax = zmax = -1e9f;
    for (uint16_t i = 0; i < samples; i++) {
        MagneticField f;
        if (!magneticField(f)) {
            return false;
        }
        xmin = f.x < xmin ? f.x : xmin;
        xmax = f.x > xmax ? f.x : xmax;
        ymin = f.y < ymin ? f.y : ymin;
        ymax = f.y > ymax ? f.y : ymax;
        zmin = f.z < zmin ? f.z : zmin;
        zmax = f.z > zmax ? f.z : zmax;
        steamiSleepMs(delayMs);
    }
    return true;
}

CalibratedField SteamiLIS2MDLCore::calibrateApply(float x, float y, float z) {
    /*Applies the current calibration (offset + scale per axis).
        Returns normalized ~unitless values.*/
    CalibratedField f;
    f.x = (x - xOff) / (xScale != 0.0f ? xScale : 1.0f);
    f.y = (y - yOff) / (yScale != 0.0f ? yScale : 1.0f);
    f.z = (z - zOff) / (zScale != 0.0f ? zScale : 1.0f);
    return f;
}

CalibrationQuality SteamiLIS2MDLCore::calibrateQuality(uint16_t samplesCheck, uint16_t delayMs) {
    /* Evaluates the quality of the current calibration over a short sample.
        Returns a dict with useful metrics: center (mean), anisotropy, XY radius dispersion.
        (Move the board a bit while flat during the measurement.)*/

    static constexpr uint16_t MAX_SAMPLES = 200;
    if (samplesCheck == 0) {
        return {0, 0, 0, 0, 0, 0, 0, 0, 0};
    }
    if (samplesCheck > MAX_SAMPLES) {
        samplesCheck = MAX_SAMPLES;
    }
    RunningStats xs, ys, zs, radius;
    for (uint16_t i = 0; i < samplesCheck; i++) {
        const CalibratedField cal = calibratedField();
        xs.add(cal.x);
        ys.add(cal.y);
        zs.add(cal.z);
        radius.add(sqrtf(cal.x * cal.x + cal.y * cal.y));
        steamiSleepMs(delayMs);
    }

    const float sx = xs.deviation();
    const float sy = ys.deviation();
    const float minSxy = (sx < sy ? sx : sy);
    const float maxSxy = (sx > sy ? sx : sy);

    CalibrationQuality q;
    q.meanX = xs.mean();
    q.meanY = ys.mean();
    q.meanZ = zs.mean();
    q.stdX = sx;
    q.stdY = sy;
    q.stdZ = zs.deviation();
    q.rMeanXY = radius.mean();
    q.rStdXY = radius.deviation();
    q.anisotropyXY = maxSxy / (minSxy + 1e-9f);
    return q;
}

void SteamiLIS2MDLCore::calibrateReset() {
    // Resets to a 'neutral' calibration (useful before re-calibrating).
    xOff = 0.0f;
    yOff = 0.0f;
    zOff = 0.0f;
    xScale = 1.0f;
    yScale = 1.0f;
    zScale = 1.0f;
}

MagCalibration SteamiLIS2MDLCore::readCalibration() const {
    return {xOff, yOff, zOff, xScale, yScale, zScale};
}

bool SteamiLIS2MDLCore::calibrateStep() {
    return calibrateMinmax3d();
}

char SteamiLIS2MDLCore::unturnedAxis(bool flat) const {
    const float scales[3] = {xScale, yScale, zScale};
    const char axes[3] = {'X', 'Y', 'Z'};
    const uint8_t count = flat ? 2 : 3;
    for (uint8_t i = 0; i < count; ++i) {
        // Written so that NaN is refused too: every comparison with NaN is false.
        if (!(2.0f * scales[i] >= MIN_CALIBRATION_RANGE_LSB)) {
            return axes[i];
        }
    }
    return '\0';
}

//--------------------------------------------------------
// -------------------- Heading functions ----------------
//--------------------------------------------------------

void SteamiLIS2MDLCore::setHeadingFilter(float alpha) {
    /*alpha=0 -> no filtering. 0.1..0.3 = light/medium smoothing.
        Filter by averaging cos/sin to avoid artifacts at 0/360°.*/
    _hfAlpha = (alpha < 0.0f) ? 0.0f : (alpha > 1.0f) ? 1.0f : alpha;
    _hfCos = 0.0f;
    _hfSin = 0.0f;
}

float SteamiLIS2MDLCore::normalizeDeg(float a) {
    a = fmod(a, 360.0f);
    if (a < 0.0f) {
        a += 360.0f;
    }
    // A tiny negative angle plus 360 rounds to 360 in float: that is north, 0.
    return a >= 360.0f ? 0.0f : a;
}

float SteamiLIS2MDLCore::applyHeadingOffsets(float angleDeg) {
    angleDeg = angleDeg + _headingOffsetDeg + _declinationDeg;
    return normalizeDeg(angleDeg);
}

float SteamiLIS2MDLCore::filterHeading(float angleDeg) {
    // Filters the angle via vector averaging; returns filtered angle (or raw if alpha=0).
    if (_hfAlpha <= 0.0f) {
        return angleDeg;
    }
    float c = cos(radians(angleDeg));
    float s = sin(radians(angleDeg));

    if (_hfCos == 0.0f && _hfSin == 0.0f) {
        _hfCos = c;
        _hfSin = s;
    } else {
        float a = _hfAlpha;
        _hfCos = (1.0f - a) * _hfCos + a * c;
        _hfSin = (1.0f - a) * _hfSin + a * s;

        float norm = sqrt(_hfCos * _hfCos + _hfSin * _hfSin);
        if (norm > 1e-6f) {
            _hfCos /= norm;
            _hfSin /= norm;
        }
    }
    return normalizeDeg(degrees(atan2(_hfSin, _hfCos)));
}

float SteamiLIS2MDLCore::headingFromVectors(float x, float y, float /* z */, bool calibrated) {
    /*Computes the angle (0..360°) from a triplet.
        - calibrated=True: applies offset/scale per axis (recommended)
        - flat only (uses XY)*/
    if (calibrated) {
        x = (x - xOff) / (xScale != 0.0f ? xScale : 1.0f);
        y = (y - yOff) / (yScale != 0.0f ? yScale : 1.0f);
    }
    // Clockwise from north, 0 when the top of the screen (the USB connector edge) points north
    // (measured on a V1c).
    float angle = degrees(atan2(-x, y));
    angle = applyHeadingOffsets(angle);
    return filterHeading(angle);
}

float SteamiLIS2MDLCore::headingFlatOnly() {
    /*Reads the sensor and returns the angle (0..360°) assuming the board is FLAT.
        Uses XY (no tilt compensation). NAN on a bus error; the heading filter is left as is.*/
    MagneticField f;
    if (!magneticField(f)) {
        return NAN;
    }
    return headingFromVectors(f.x, f.y, f.z, true);
}

float SteamiLIS2MDLCore::headingFromVectorsTilt(float x, float y, float z, float ax, float ay,
                                                float az, bool calibrated) {
    /*Tilt-compensated angle (0..360°) from a field triplet and an ISM330DL acceleration in g.
        Board frame and axes: see LIS2MDL_MAG_Z_SIGN. The field is projected on the horizontal
        plane: east = b x up, north = up x east, heading = atan2(T . east, T . north).*/
    const float g = sqrt(ax * ax + ay * ay + az * az);
    if (!(g > 0.0f)) {
        return NAN;  // no gravity (failed accelerometer read): no horizontal plane
    }
    if (calibrated) {
        x = (x - xOff) / (xScale != 0.0f ? xScale : 1.0f);
        y = (y - yOff) / (yScale != 0.0f ? yScale : 1.0f);
        z = (z - zOff) / (zScale != 0.0f ? zScale : 1.0f);
    }
    const float ur = -ay / g;  // up vector in the board frame
    const float ut = -ax / g;
    const float uu = -az / g;
    const float bu = LIS2MDL_MAG_Z_SIGN * z;
    const float dot = x * ur + y * ut + bu * uu;
    const float east = bu * ur - x * uu;
    const float north = y - ut * dot;
    // Flat (ur = ut = 0, uu = 1): east = -x and north = y, as in headingFromVectors().
    float angle = degrees(atan2(east, north));
    angle = applyHeadingOffsets(angle);
    return filterHeading(angle);
}

float SteamiLIS2MDLCore::headingWithTiltCompensation(const Vec3f& accel) {
    MagneticField f;
    if (!magneticField(f)) {
        return NAN;
    }
    return headingFromVectorsTilt(f.x, f.y, f.z, accel.x, accel.y, accel.z, true);
}

float SteamiLIS2MDLCore::headingWithTiltCompensation(Vec3f (*readAccel)()) {
    /*Tilt-compensated compass. readAccel() returns the ISM330DL acceleration (ax, ay, az) in g.*/
    MagneticField f;
    if (!magneticField(f)) {
        return NAN;
    }
    const Vec3f accel = readAccel();
    return headingFromVectorsTilt(f.x, f.y, f.z, accel.x, accel.y, accel.z, true);
}

const char* SteamiLIS2MDLCore::directionLabel(float angle) {
    // Returns N/NE/E/... ; if angle=-1, reads headingFlatOnly(). "" for NAN (failed read).
    if (angle < 0.0f) {
        angle = headingFlatOnly();
    }
    if (isnan(angle)) {
        return "";
    }
    const char* dirs[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return dirs[(int)((angle + 22.5f) / 45.0f) % 8];
}

//--------------------------------------------------------
// -------------------- Power/reset functions ------------
//--------------------------------------------------------

const char* SteamiLIS2MDLCore::getMode() {
    uint8_t r = readReg(LIS2MDL_CFG_REG_A);
    uint8_t md = r & 0b11;
    if (md == 0b00)
        return "continuous";
    if (md == 0b01)
        return "single";
    return "idle";
}

void SteamiLIS2MDLCore::powerOff() {
    // Switches to IDLE mode (low power).
    uint8_t r = readReg(LIS2MDL_CFG_REG_A);
    r = (r & ~0b11) | 0b11;
    writeReg(LIS2MDL_CFG_REG_A, r);
}

bool SteamiLIS2MDLCore::powerOn(const char* mode) {
    // Power on the sensor: 'continuous' (default) or 'single'.
    if (mode == nullptr) {
        return false;
    }
    uint8_t md;
    if (strcmp(mode, "continuous") == 0) {
        md = 0b00;
    } else if (strcmp(mode, "single") == 0) {
        md = 0b01;
    } else {
        return false;
    }
    uint8_t r = readReg(LIS2MDL_CFG_REG_A);
    r = (r & ~0b11) | md;
    writeReg(LIS2MDL_CFG_REG_A, r);
    return true;
}

void SteamiLIS2MDLCore::softReset(uint16_t waitMs) {
    /*SOFT_RST (bit5) in CFG_REG_A.
        The bit auto-clears; after reset, the sensor returns to default values (idle mode expected).
        */
    endMeasurement();
    uint8_t r = readReg(LIS2MDL_CFG_REG_A);
    r |= 1 << 5;
    writeReg(LIS2MDL_CFG_REG_A, r);
    steamiSleepMs(waitMs);
}

void SteamiLIS2MDLCore::reboot(uint16_t waitMs) {
    /*REBOOT (bit6) in CFG_REG_A: reload internal registers.
        The bit auto-clears.
        */
    uint8_t r = readReg(LIS2MDL_CFG_REG_A);
    r |= 1 << 6;
    writeReg(LIS2MDL_CFG_REG_A, r);
    steamiSleepMs(waitMs);
}