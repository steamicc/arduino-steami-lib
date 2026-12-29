// SPDX-License-Identifier: GPL-3.0-or-later
#include "SteamiWsenPadsCore.h"

#include <SteamiTime.h>
#include <math.h>
#include <stdint.h>

// ---------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------

bool SteamiWsenPadsCore::begin() {
    steamiSleepMs(BOOT_DELAY_MS);
    if (!isPresent()) {
        return false;
    }
    if (!waitBoot()) {
        return false;
    }
    if (deviceId() != WSEN_PADS_DEVICE_ID) {
        return false;
    }
    configureDefault();
    return true;
}

uint8_t SteamiWsenPadsCore::deviceId() {
    return readReg(REG_DEVICE_ID);
}

void SteamiWsenPadsCore::softReset() {
    i2cUpdate(REG_CTRL_2, CTRL2_SWRESET, CTRL2_SWRESET);
    steamiSleepMs(1);
    configureDefault();
}

bool SteamiWsenPadsCore::reboot() {
    i2cUpdate(REG_CTRL_2, CTRL2_BOOT, CTRL2_BOOT);
    if (!waitBoot()) {
        return false;
    }
    configureDefault();
    return true;
}

void SteamiWsenPadsCore::powerOff() {
    // ODR = 000 puts the part in power-down. ONE_SHOT is only effective
    // from this state.
    i2cUpdate(REG_CTRL_1, CTRL1_ODR_MASK, ODR_POWER_DOWN << CTRL1_ODR_SHIFT);
}

bool SteamiWsenPadsCore::powerOn(uint8_t odr) {
    return setContinuous(odr);
}

// ---------------------------------------------------------------------
// Reading
// ---------------------------------------------------------------------

float SteamiWsenPadsCore::pressureHpa() {
    int32_t raw = pressureRaw();
    if (raw == INT32_MIN) {
        return NAN;
    }
    return raw * PRESSURE_HPA_PER_DIGIT;
}

float SteamiWsenPadsCore::pressurePa() {
    int32_t raw = pressureRaw();
    if (raw == INT32_MIN) {
        return NAN;
    }
    return raw * PRESSURE_PA_PER_DIGIT;
}

float SteamiWsenPadsCore::pressureKpa() {
    int32_t raw = pressureRaw();
    if (raw == INT32_MIN) {
        return NAN;
    }
    return raw * PRESSURE_KPA_PER_DIGIT;
}

float SteamiWsenPadsCore::temperature() {
    int32_t raw = temperatureRaw();
    if (raw == INT32_MIN) {
        return NAN;
    }
    float factory = raw * TEMPERATURE_C_PER_DIGIT;
    return _tempGain * factory + _tempOffset;
}

SteamiWsenPadsCore::ReadResult SteamiWsenPadsCore::read() {
    if (!ensureData()) {
        return {NAN, NAN};
    }
    return readSensorData();
}

// ---------------------------------------------------------------------
// Status
// ---------------------------------------------------------------------

bool SteamiWsenPadsCore::dataReady() {
    uint8_t s = status();
    return (s & (STATUS_P_DA | STATUS_T_DA)) == (STATUS_P_DA | STATUS_T_DA);
}

bool SteamiWsenPadsCore::pressureReady() {
    return (status() & STATUS_P_DA) != 0;
}

bool SteamiWsenPadsCore::temperatureReady() {
    return (status() & STATUS_T_DA) != 0;
}

// ---------------------------------------------------------------------
// Modes
// ---------------------------------------------------------------------

bool SteamiWsenPadsCore::setContinuous(uint8_t odr, bool lowNoise, bool lowPass,
                                       bool lowPassStrong) {
    if (odr < ODR_1_HZ || odr > ODR_200_HZ || (lowNoise && odr >= ODR_100_HZ)) {
        return false;
    }
    // LOW_NOISE_EN only changes in power-down.
    powerOff();
    if (!i2cUpdate(REG_CTRL_2, CTRL2_LOW_NOISE_EN, lowNoise ? CTRL2_LOW_NOISE_EN : 0)) {
        return false;
    }
    uint8_t ctrl1 = static_cast<uint8_t>(CTRL1_BDU | (odr << CTRL1_ODR_SHIFT));
    if (lowPass) {
        ctrl1 |= CTRL1_EN_LPFP | (lowPassStrong ? CTRL1_LPFP_CFG : 0);
    }
    return i2cWrite(REG_CTRL_1, &ctrl1, 1);
}

void SteamiWsenPadsCore::triggerOneShot(bool lowNoise) {
    // The ONE_SHOT bit and LOW_NOISE_EN need the power-down.
    powerOff();
    i2cUpdate(REG_CTRL_2, CTRL2_LOW_NOISE_EN, lowNoise ? CTRL2_LOW_NOISE_EN : 0);
    startOneShot();
}

void SteamiWsenPadsCore::startOneShot() {
    // Non-blocking: callers that need to wait for the result poll dataReady().
    // Read the outputs to clear P_DA and T_DA, as the WSEN-HIDS driver does
    // (to confirm on this chip): a sample left unread must not be taken for
    // the new one.
    (void)readSensorData();
    i2cUpdate(REG_CTRL_2, CTRL2_ONE_SHOT, CTRL2_ONE_SHOT);
}

SteamiWsenPadsCore::ReadResult SteamiWsenPadsCore::readOneShot(bool lowNoise) {
    triggerOneShot(lowNoise);
    if (!waitForDataReady()) {
        return {NAN, NAN};
    }
    return readSensorData();
}

// ---------------------------------------------------------------------
// Calibration
// ---------------------------------------------------------------------

void SteamiWsenPadsCore::setTemperatureOffset(float offset) {
    _tempGain = 1.0f;
    _tempOffset = offset;
}

bool SteamiWsenPadsCore::calibrateTemperature(float refLow, float measLow, float refHigh,
                                              float measHigh) {
    const float span = measHigh - measLow;
    if (span == 0.0f) {
        return false;
    }
    _tempGain = (refHigh - refLow) / span;
    _tempOffset = refLow - _tempGain * measLow;
    return true;
}

// ---------------------------------------------------------------------
// Driver-specific tuning
// ---------------------------------------------------------------------

void SteamiWsenPadsCore::enableLowPass(bool strong) {
    i2cUpdate(REG_CTRL_1, CTRL1_EN_LPFP | CTRL1_LPFP_CFG,
              CTRL1_EN_LPFP | (strong ? CTRL1_LPFP_CFG : 0));
}

void SteamiWsenPadsCore::disableLowPass() {
    i2cUpdate(REG_CTRL_1, CTRL1_EN_LPFP | CTRL1_LPFP_CFG, 0);
}

bool SteamiWsenPadsCore::enableLowNoise() {
    return setLowNoise(true);
}

bool SteamiWsenPadsCore::disableLowNoise() {
    return setLowNoise(false);
}

bool SteamiWsenPadsCore::setLowNoise(bool enabled) {
    uint8_t ctrl1;
    if (!i2cRead(REG_CTRL_1, &ctrl1, 1)) {
        return false;
    }
    const uint8_t odr = (ctrl1 & CTRL1_ODR_MASK) >> CTRL1_ODR_SHIFT;
    if (enabled && odr >= ODR_100_HZ) {
        return false;
    }
    // LOW_NOISE_EN only changes in power-down.
    const uint8_t stopped = ctrl1 & static_cast<uint8_t>(~CTRL1_ODR_MASK);
    if (odr != ODR_POWER_DOWN && !i2cWrite(REG_CTRL_1, &stopped, 1)) {
        return false;
    }
    const bool changed =
        i2cUpdate(REG_CTRL_2, CTRL2_LOW_NOISE_EN, enabled ? CTRL2_LOW_NOISE_EN : 0);
    const bool restarted = odr == ODR_POWER_DOWN || i2cWrite(REG_CTRL_1, &ctrl1, 1);
    return changed && restarted;
}

// ---------------------------------------------------------------------
// I2C helpers
// ---------------------------------------------------------------------

bool SteamiWsenPadsCore::isPresent() {
    return i2cSend(nullptr, 0);
}

uint8_t SteamiWsenPadsCore::readReg(uint8_t reg) {
    uint8_t value = 0;
    i2cRead(reg, &value, 1);
    return value;
}

bool SteamiWsenPadsCore::readBlock(uint8_t reg, uint8_t* buf, size_t len) {
    return i2cRead(reg, buf, len);
}

void SteamiWsenPadsCore::writeReg(uint8_t reg, uint8_t value) {
    i2cWrite(reg, &value, 1);
}

// ---------------------------------------------------------------------
// Boot helpers
// ---------------------------------------------------------------------

bool SteamiWsenPadsCore::waitBoot(uint32_t timeoutMs) {
    uint32_t start = steamiMillis();
    while (readReg(REG_INT_SOURCE) & INT_SOURCE_BOOT_ON) {
        if ((steamiMillis() - start) > timeoutMs) {
            return false;
        }
        steamiSleepMs(1);
    }
    return true;
}

void SteamiWsenPadsCore::configureDefault() {
    // Auto-increment for multi-byte reads, low-noise off, BDU enabled,
    // ODR = power-down. LPF is left untouched.
    i2cUpdate(REG_CTRL_2, CTRL2_IF_ADD_INC | CTRL2_LOW_NOISE_EN, CTRL2_IF_ADD_INC);
    writeReg(REG_CTRL_1, CTRL1_BDU);
}

// ---------------------------------------------------------------------
// Data path
// ---------------------------------------------------------------------

bool SteamiWsenPadsCore::ensureData() {
    // A failed read is not "power-down": a one-shot would stop the continuous mode.
    uint8_t ctrl1;
    if (!i2cRead(REG_CTRL_1, &ctrl1, 1)) {
        return false;
    }
    if ((ctrl1 & CTRL1_ODR_MASK) != 0) {
        return true;
    }
    startOneShot();
    return waitForDataReady();
}

bool SteamiWsenPadsCore::waitForDataReady(uint32_t timeoutMs) {
    uint32_t start = steamiMillis();
    while ((steamiMillis() - start) < timeoutMs) {
        if (dataReady()) {
            return true;
        }
        steamiSleepMs(1);
    }
    return false;
}

uint8_t SteamiWsenPadsCore::status() {
    return readReg(REG_STATUS);
}

int32_t SteamiWsenPadsCore::pressureRaw() {
    if (!ensureData()) {
        return INT32_MIN;
    }
    uint8_t data[3];
    if (!readBlock(REG_DATA_P_XL, data, 3)) {
        return INT32_MIN;
    }
    uint32_t raw = (static_cast<uint32_t>(data[2]) << 16) | (static_cast<uint32_t>(data[1]) << 8) |
                   static_cast<uint32_t>(data[0]);
    return toSigned24(raw);
}

int32_t SteamiWsenPadsCore::temperatureRaw() {
    if (!ensureData()) {
        return INT32_MIN;
    }
    uint8_t data[2];
    if (!readBlock(REG_DATA_T_L, data, 2)) {
        return INT32_MIN;
    }
    uint16_t raw = static_cast<uint16_t>((data[1] << 8) | data[0]);
    return toSigned16(raw);
}

SteamiWsenPadsCore::ReadResult SteamiWsenPadsCore::readSensorData() {
    uint8_t pData[3];
    uint8_t tData[2];
    if (!readBlock(REG_DATA_P_XL, pData, 3) || !readBlock(REG_DATA_T_L, tData, 2)) {
        return {NAN, NAN};
    }
    uint32_t pBits = (static_cast<uint32_t>(pData[2]) << 16) |
                     (static_cast<uint32_t>(pData[1]) << 8) | static_cast<uint32_t>(pData[0]);
    int32_t pRaw = toSigned24(pBits);

    uint16_t tBits = static_cast<uint16_t>((tData[1] << 8) | tData[0]);
    int32_t tRaw = toSigned16(tBits);

    float tFactory = tRaw * TEMPERATURE_C_PER_DIGIT;
    float tC = _tempGain * tFactory + _tempOffset;
    return {pRaw * PRESSURE_HPA_PER_DIGIT, tC};
}

// ---------------------------------------------------------------------
// Conversion utilities
// ---------------------------------------------------------------------

int32_t SteamiWsenPadsCore::toSigned24(uint32_t value) {
    if (value & 0x800000u) {
        return static_cast<int32_t>(value) - 0x1000000;
    }
    return static_cast<int32_t>(value);
}

int32_t SteamiWsenPadsCore::toSigned16(uint16_t value) {
    if (value & 0x8000u) {
        return static_cast<int32_t>(value) - 0x10000;
    }
    return static_cast<int32_t>(value);
}
