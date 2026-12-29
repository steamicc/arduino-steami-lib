// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiWsenHidsCore.h"

#include <SteamiTime.h>
#include <math.h>

bool SteamiWsenHidsCore::begin() {
    if (deviceId() != WSEN_HIDS_WHO_AM_I_VALUE) {
        return false;
    }
    // The chip lives on its own VDD rail on the STeaMi — an MCU reset
    // does NOT power-cycle it. Force AV_CONF, CTRL2 and CTRL1 to defaults
    // so we don't inherit max-averaging, a latched ONE_SHOT bit, the
    // heater or a running continuous mode from whatever sketch ran
    // previously. CTRL1 leaves the part in power-down with ODR = 00 (only
    // BDU as configured), as the MicroPython driver writes CTRL_1 = 0.
    // Measurement methods auto-trigger on demand; users that want
    // streaming call setContinuous().
    _avConf = WSEN_HIDS_AV_CONF_DEFAULT;
    writeReg(WSEN_HIDS_REG_AV_CONF, _avConf);
    writeReg(WSEN_HIDS_REG_CTRL2, 0x00);
    writeReg(WSEN_HIDS_REG_CTRL1, _bdu);

    return loadCalibration();
}

uint8_t SteamiWsenHidsCore::deviceId() {
    return readReg(WSEN_HIDS_REG_WHO_AM_I);
}

void SteamiWsenHidsCore::reboot() {
    i2cUpdate(WSEN_HIDS_REG_CTRL2, WSEN_HIDS_CTRL2_BOOT, WSEN_HIDS_CTRL2_BOOT);
    // BOOT clears itself when the reload completes. Poll with a bounded
    // timeout so a stuck bus doesn't hang the caller.
    for (uint8_t i = 0; i < 20; ++i) {
        if ((readReg(WSEN_HIDS_REG_CTRL2) & WSEN_HIDS_CTRL2_BOOT) == 0) {
            break;
        }
        steamiSleepMs(5);
    }
    loadCalibration();
}

void SteamiWsenHidsCore::softReset() {
    reboot();
}

void SteamiWsenHidsCore::powerOn() {
    i2cUpdate(WSEN_HIDS_REG_CTRL1, WSEN_HIDS_CTRL1_PD | WSEN_HIDS_CTRL1_BDU,
              WSEN_HIDS_CTRL1_PD | _bdu);
    // The chip may have lost its registers since begin().
    writeReg(WSEN_HIDS_REG_AV_CONF, _avConf);
    loadCalibration();
}

void SteamiWsenHidsCore::powerOff() {
    i2cUpdate(WSEN_HIDS_REG_CTRL1, WSEN_HIDS_CTRL1_PD, 0);
}

bool SteamiWsenHidsCore::dataReady() {
    return (status() & (WSEN_HIDS_STATUS_H_DA | WSEN_HIDS_STATUS_T_DA)) ==
           (WSEN_HIDS_STATUS_H_DA | WSEN_HIDS_STATUS_T_DA);
}

bool SteamiWsenHidsCore::temperatureReady() {
    return (status() & WSEN_HIDS_STATUS_T_DA) != 0;
}

bool SteamiWsenHidsCore::humidityReady() {
    return (status() & WSEN_HIDS_STATUS_H_DA) != 0;
}

float SteamiWsenHidsCore::temperature() {
    return read().temperature;
}

float SteamiWsenHidsCore::humidity() {
    return read().humidity;
}

SteamiWsenHidsCore::ReadResult SteamiWsenHidsCore::read() {
    uint8_t ctrl1;
    if (!i2cRead(WSEN_HIDS_REG_CTRL1, &ctrl1, 1)) {
        return {NAN, NAN};
    }
    if (!isContinuous(ctrl1)) {
        // Power-down, or PD = 1 with ODR = 00 (after powerOn() on a fresh
        // chip): no conversion is running, so the output registers are
        // stale. Bring the chip up in continuous mode at 12.5 Hz rather
        // than through CTRL2.ONE_SHOT, which latches at 1 and converts
        // nothing on the STeaMi V1a/V1b (steamicc/micropython-steami-lib#425).
        // 12.5 Hz keeps the first-sample latency under ~80 ms, and the
        // chip stays awake so the next reads are immediate.
        // Reading the outputs first clears H_DA and T_DA: a sample left
        // unread (continuous mode, then powerOff()) is not taken as new.
        readOutputs();
        setContinuous(WSEN_HIDS_ODR_12_5_HZ);
        if (!waitForDataReady()) {
            // Device never reported fresh data — bus issue or missing
            // sensor. Surface the failure as NaN so silent stale
            // readings can't propagate; callers can check with isnan().
            return {NAN, NAN};
        }
    }
    return readOutputs();
}

SteamiWsenHidsCore::ReadResult SteamiWsenHidsCore::readOutputs() {
    uint8_t humBytes[2];
    uint8_t tempBytes[2];
    if (!readRegs(WSEN_HIDS_REG_HUMIDITY_OUT_L, humBytes, 2) ||
        !readRegs(WSEN_HIDS_REG_TEMP_OUT_L, tempBytes, 2)) {
        return {NAN, NAN};
    }

    int16_t humRaw = static_cast<int16_t>(humBytes[0] | (humBytes[1] << 8));
    int16_t tempRaw = static_cast<int16_t>(tempBytes[0] | (tempBytes[1] << 8));

    return {computeTemperature(tempRaw), computeHumidity(humRaw)};
}

bool SteamiWsenHidsCore::setContinuous(uint8_t odr) {
    if (odr < WSEN_HIDS_ODR_1_HZ || odr > WSEN_HIDS_ODR_12_5_HZ) {
        return false;
    }
    uint8_t ctrl1 = WSEN_HIDS_CTRL1_PD | _bdu | odr;
    return i2cWrite(WSEN_HIDS_REG_CTRL1, &ctrl1, 1);
}

void SteamiWsenHidsCore::enableBdu(bool enabled) {
    _bdu = enabled ? WSEN_HIDS_CTRL1_BDU : 0;
    i2cUpdate(WSEN_HIDS_REG_CTRL1, WSEN_HIDS_CTRL1_BDU, _bdu);
}

void SteamiWsenHidsCore::setOneShotMode() {
    i2cUpdate(WSEN_HIDS_REG_CTRL1,
              WSEN_HIDS_CTRL1_PD | WSEN_HIDS_CTRL1_BDU | WSEN_HIDS_CTRL1_ODR_MASK,
              WSEN_HIDS_CTRL1_PD | _bdu | WSEN_HIDS_ODR_ONE_SHOT);
}

void SteamiWsenHidsCore::enableHeater(bool enabled) {
    i2cUpdate(WSEN_HIDS_REG_CTRL2, WSEN_HIDS_CTRL2_HEATER, enabled ? WSEN_HIDS_CTRL2_HEATER : 0);
}

void SteamiWsenHidsCore::triggerOneShot() {
    // Must be powered on at ODR=one-shot for the ONE_SHOT bit to matter.
    // Read-modify-write of CTRL2 keeps the heater as the caller set it.
    setOneShotMode();
    i2cUpdate(WSEN_HIDS_REG_CTRL2, WSEN_HIDS_CTRL2_ONE_SHOT, WSEN_HIDS_CTRL2_ONE_SHOT);
}

SteamiWsenHidsCore::ReadResult SteamiWsenHidsCore::readOneShot() {
    // One sample in continuous mode at 12.5 Hz, then CTRL1 back as it was
    // (power-down after begin()), also on timeout. CTRL2.ONE_SHOT is not
    // used: it converts nothing on the STeaMi V1a/V1b (#425). Same flow as
    // read_one_shot() in the MicroPython driver.
    uint8_t ctrl1;
    if (!i2cRead(WSEN_HIDS_REG_CTRL1, &ctrl1, 1)) {
        return {NAN, NAN};
    }
    // Reading the outputs clears H_DA and T_DA: a sample left unread
    // (continuous mode, triggerOneShot()) is not taken as new.
    readOutputs();
    setContinuous(WSEN_HIDS_ODR_12_5_HZ);
    ReadResult result = {NAN, NAN};
    if (waitForDataReady()) {
        result = readOutputs();
    }
    writeReg(WSEN_HIDS_REG_CTRL1, ctrl1);
    return result;
}

void SteamiWsenHidsCore::setAveraging(uint8_t humidityAvg, uint8_t temperatureAvg) {
    uint8_t value = static_cast<uint8_t>(humidityAvg & WSEN_HIDS_AV_CONF_AVGH_MASK) |
                    static_cast<uint8_t>((temperatureAvg << WSEN_HIDS_AV_CONF_AVGT_SHIFT) &
                                         WSEN_HIDS_AV_CONF_AVGT_MASK);
    _avConf = value;
    writeReg(WSEN_HIDS_REG_AV_CONF, value);
}

void SteamiWsenHidsCore::setTemperatureOffset(float offset) {
    _tempGain = 1.0f;
    _tempOffset = offset;
}

bool SteamiWsenHidsCore::calibrateTemperature(float refLow, float measLow, float refHigh,
                                              float measHigh) {
    const float span = measHigh - measLow;
    if (span == 0.0f) {
        return false;
    }
    _tempGain = (refHigh - refLow) / span;
    _tempOffset = refLow - _tempGain * measLow;
    return true;
}

uint8_t SteamiWsenHidsCore::status() {
    return readReg(WSEN_HIDS_REG_STATUS);
}

uint8_t SteamiWsenHidsCore::readReg(uint8_t reg) {
    uint8_t value = 0;
    i2cRead(reg, &value, 1);
    return value;
}

void SteamiWsenHidsCore::writeReg(uint8_t reg, uint8_t value) {
    i2cWrite(reg, &value, 1);
}

bool SteamiWsenHidsCore::readRegs(uint8_t reg, uint8_t* buf, size_t len) {
    return i2cRead(reg | WSEN_HIDS_AUTO_INCREMENT, buf, len);
}

bool SteamiWsenHidsCore::loadCalibration() {
    uint8_t block[16];
    if (!readRegs(WSEN_HIDS_REG_H0_RH_X2, block, 16)) {
        return false;
    }

    // H0_rH and H1_rH are stored as %RH * 2.
    float h0Rh = block[0] * 0.5f;
    float h1Rh = block[1] * 0.5f;

    // T0_degC / T1_degC are 10-bit unsigned values * 8. The high 2 bits of
    // each live in the shared T1_T0_MSB register at block offset 5.
    uint8_t msb = block[5];
    uint16_t t0Raw = ((msb & 0x03) << 8) | block[2];
    uint16_t t1Raw = ((msb & 0x0C) << 6) | block[3];
    float t0DegC = t0Raw / 8.0f;
    float t1DegC = t1Raw / 8.0f;

    // 16-bit signed ADC reference points. T1_T0_MSB sits at offset 5,
    // so the OUT registers follow with one byte of gap: H0_T0_OUT at
    // offsets 6-7, H1_T0_OUT at 10-11, T0_OUT at 12-13, T1_OUT at 14-15.
    int16_t h0Out = static_cast<int16_t>(block[6] | (block[7] << 8));
    int16_t h1Out = static_cast<int16_t>(block[10] | (block[11] << 8));
    int16_t t0Out = static_cast<int16_t>(block[12] | (block[13] << 8));
    int16_t t1Out = static_cast<int16_t>(block[14] | (block[15] << 8));

    if (t1Out != t0Out) {
        _tempSlope = (t1DegC - t0DegC) / static_cast<float>(t1Out - t0Out);
        _tempIntercept = t0DegC - _tempSlope * static_cast<float>(t0Out);
    }
    if (h1Out != h0Out) {
        _humSlope = (h1Rh - h0Rh) / static_cast<float>(h1Out - h0Out);
        _humIntercept = h0Rh - _humSlope * static_cast<float>(h0Out);
    }
    return true;
}

bool SteamiWsenHidsCore::isContinuous(uint8_t ctrl1) {
    return (ctrl1 & WSEN_HIDS_CTRL1_PD) != 0 && (ctrl1 & WSEN_HIDS_CTRL1_ODR_MASK) != 0;
}

bool SteamiWsenHidsCore::waitForDataReady(uint32_t timeoutMs) {
    uint32_t start = steamiMillis();
    while (steamiMillis() - start < timeoutMs) {
        if (dataReady()) {
            return true;
        }
        steamiSleepMs(1);
    }
    return false;
}

float SteamiWsenHidsCore::computeTemperature(int16_t raw) {
    float factory = _tempIntercept + _tempSlope * static_cast<float>(raw);
    return _tempGain * factory + _tempOffset;
}

float SteamiWsenHidsCore::computeHumidity(int16_t raw) {
    float value = _humIntercept + _humSlope * static_cast<float>(raw);
    if (value < 0.0f)
        return 0.0f;
    if (value > 100.0f)
        return 100.0f;
    return value;
}
