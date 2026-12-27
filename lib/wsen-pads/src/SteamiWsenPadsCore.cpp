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
    updateReg(REG_CTRL_2, CTRL2_SWRESET, CTRL2_SWRESET);
    steamiSleepMs(1);
    configureDefault();
}

void SteamiWsenPadsCore::reboot() {
    updateReg(REG_CTRL_2, CTRL2_BOOT, CTRL2_BOOT);
    waitBoot();
    configureDefault();
}

void SteamiWsenPadsCore::powerOff() {
    // ODR = 000 puts the part in power-down. ONE_SHOT is only effective
    // from this state.
    updateReg(REG_CTRL_1, CTRL1_ODR_MASK, ODR_POWER_DOWN << CTRL1_ODR_SHIFT);
}

void SteamiWsenPadsCore::powerOn() {
    setContinuous(ODR_1_HZ);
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
    if (!isPoweredOn()) {
        triggerOneShot();
        if (!waitForDataReady()) {
            return {NAN, NAN};
        }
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

void SteamiWsenPadsCore::setContinuous(uint8_t odr) {
    // Build CTRL_1 with the requested ODR plus BDU. LPF and low-noise
    // bits live elsewhere (CTRL_2 / CTRL_1.LPFP) and aren't touched here
    // — callers layer them on with enableLowPass / enableLowNoise.
    uint8_t ctrl1 = CTRL1_BDU | ((odr << CTRL1_ODR_SHIFT) & CTRL1_ODR_MASK);
    writeReg(REG_CTRL_1, ctrl1);
}

void SteamiWsenPadsCore::triggerOneShot() {
    // The ONE_SHOT bit only matters when ODR = 000, so put the part in
    // power-down first. Non-blocking: callers that need to wait for the
    // result poll dataReady() (or use readOneShot()).
    powerOff();
    // Read the outputs to clear P_DA and T_DA, as the WSEN-HIDS driver does
    // (to confirm on this chip): a sample left unread must not be taken for
    // the new one.
    (void)readSensorData();
    updateReg(REG_CTRL_2, CTRL2_ONE_SHOT, CTRL2_ONE_SHOT);
}

SteamiWsenPadsCore::ReadResult SteamiWsenPadsCore::readOneShot() {
    triggerOneShot();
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
    uint8_t current = readReg(REG_CTRL_1);
    current |= CTRL1_EN_LPFP;
    if (strong) {
        current |= CTRL1_LPFP_CFG;
    } else {
        current &= ~CTRL1_LPFP_CFG;
    }
    writeReg(REG_CTRL_1, current);
}

void SteamiWsenPadsCore::disableLowPass() {
    uint8_t current = readReg(REG_CTRL_1);
    current &= ~(CTRL1_EN_LPFP | CTRL1_LPFP_CFG);
    writeReg(REG_CTRL_1, current);
}

void SteamiWsenPadsCore::enableLowNoise() {
    // Datasheet: LOW_NOISE_EN must only be modified while in power-down.
    // Caller is expected to be in power-down (e.g. right after begin())
    // or to call powerOff() first.
    updateReg(REG_CTRL_2, CTRL2_LOW_NOISE_EN, CTRL2_LOW_NOISE_EN);
}

void SteamiWsenPadsCore::disableLowNoise() {
    updateReg(REG_CTRL_2, CTRL2_LOW_NOISE_EN, 0);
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

void SteamiWsenPadsCore::updateReg(uint8_t reg, uint8_t mask, uint8_t value) {
    uint8_t current = readReg(reg);
    current = (current & ~mask) | (value & mask);
    writeReg(reg, current);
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
    updateReg(REG_CTRL_2, CTRL2_IF_ADD_INC | CTRL2_LOW_NOISE_EN, CTRL2_IF_ADD_INC);
    writeReg(REG_CTRL_1, CTRL1_BDU);
}

// ---------------------------------------------------------------------
// Data path
// ---------------------------------------------------------------------

bool SteamiWsenPadsCore::isPoweredOn() {
    return (readReg(REG_CTRL_1) & CTRL1_ODR_MASK) != 0;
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
    if (!isPoweredOn()) {
        triggerOneShot();
        if (!waitForDataReady()) {
            return INT32_MIN;
        }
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
    if (!isPoweredOn()) {
        triggerOneShot();
        if (!waitForDataReady()) {
            return INT32_MIN;
        }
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
