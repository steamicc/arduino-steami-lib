// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiBME280Core.h"

#include <SteamiTime.h>
#include <math.h>

bool SteamiBME280Core::begin() {
    _initialized = false;
    if (deviceId() != BME280_CHIP_ID_VALUE) {
        return false;
    }
    // The chip is not power-cycled by an MCU reset: wait for the NVM copy,
    // then force a known configuration so nothing is inherited from the
    // sketch that ran before.
    if (!waitBoot() || !loadCalibration()) {
        return false;
    }
    configureDefault();
    _initialized = true;
    return true;
}

uint8_t SteamiBME280Core::deviceId() {
    return readReg(BME280_REG_CHIP_ID);
}

void SteamiBME280Core::softReset() {
    writeReg(BME280_REG_SOFT_RESET, BME280_SOFT_RESET_CMD);
    steamiSleepMs(BME280_RESET_DELAY_MS);
    // A reset never makes a driver usable that begin() did not accept.
    bool ok = waitBoot() && loadCalibration();
    configureDefault();
    _initialized = _initialized && ok;
}

void SteamiBME280Core::powerOn() {
    setMode(BME280_MODE_NORMAL);
    _oneShotPending = false;
}

void SteamiBME280Core::powerOff() {
    setMode(BME280_MODE_SLEEP);
    _oneShotPending = false;
}

bool SteamiBME280Core::dataReady() {
    if (_oneShotPending) {
        return oneShotDone();
    }
    return conversionIdle();
}

bool SteamiBME280Core::temperatureReady() {
    return dataReady();
}

bool SteamiBME280Core::pressureReady() {
    return dataReady();
}

bool SteamiBME280Core::humidityReady() {
    return dataReady();
}

float SteamiBME280Core::temperature() {
    return read().temperature;
}

float SteamiBME280Core::humidity() {
    return read().humidity;
}

float SteamiBME280Core::pressureHpa() {
    return read().pressure;
}

SteamiBME280Core::ReadResult SteamiBME280Core::read() {
    bool measured = false;
    if (!_initialized || !ensureData(measured)) {
        return {NAN, NAN, NAN};
    }
    return readData(measured);
}

void SteamiBME280Core::setContinuous(uint8_t standby) {
    setStandby(standby);
    powerOn();
}

void SteamiBME280Core::triggerOneShot() {
    _oneShotPending = startForced();
}

SteamiBME280Core::ReadResult SteamiBME280Core::readOneShot() {
    if (!_initialized) {
        return {NAN, NAN, NAN};
    }
    _oneShotPending = false;
    if (!startForced() || !waitMeasurement()) {
        return {NAN, NAN, NAN};
    }
    return readData(true);
}

void SteamiBME280Core::setOversampling(uint8_t temperature, uint8_t pressure, uint8_t humidity) {
    if (humidity != BME280_OSRS_KEEP) {
        writeReg(BME280_REG_CTRL_HUM, humidity & BME280_OSRS_MASK);
    }
    uint8_t ctrl;
    if (!readRegs(BME280_REG_CTRL_MEAS, &ctrl, 1)) {
        return;
    }
    if (temperature != BME280_OSRS_KEEP) {
        ctrl = (ctrl & ~(BME280_OSRS_MASK << BME280_OSRS_T_SHIFT)) |
               ((temperature & BME280_OSRS_MASK) << BME280_OSRS_T_SHIFT);
    }
    if (pressure != BME280_OSRS_KEEP) {
        ctrl = (ctrl & ~(BME280_OSRS_MASK << BME280_OSRS_P_SHIFT)) |
               ((pressure & BME280_OSRS_MASK) << BME280_OSRS_P_SHIFT);
    }
    // CTRL_HUM only takes effect once CTRL_MEAS is written (datasheet
    // section 5.4.3), so CTRL_MEAS is always rewritten.
    writeReg(BME280_REG_CTRL_MEAS, ctrl);
}

void SteamiBME280Core::setIirFilter(uint8_t coefficient) {
    writeConfig(BME280_FILTER_MASK, BME280_FILTER_SHIFT, coefficient);
}

void SteamiBME280Core::setStandby(uint8_t standby) {
    writeConfig(BME280_STANDBY_MASK, BME280_STANDBY_SHIFT, standby);
}

uint32_t SteamiBME280Core::measurementTimeMs() {
    return measurementTimeMs(readReg(BME280_REG_CTRL_MEAS), readReg(BME280_REG_CTRL_HUM));
}

uint32_t SteamiBME280Core::measurementTimeMs(uint8_t ctrl, uint8_t ctrlHum) {
    uint8_t osrsT = (ctrl >> BME280_OSRS_T_SHIFT) & BME280_OSRS_MASK;
    uint8_t osrsP = (ctrl >> BME280_OSRS_P_SHIFT) & BME280_OSRS_MASK;
    uint8_t osrsH = ctrlHum & BME280_OSRS_MASK;

    // Datasheet section 9.1, in microseconds. Codes above x16 behave as x16.
    auto samples = [](uint8_t osrs) -> uint32_t {
        return 1UL << ((osrs > BME280_OSRS_X16 ? BME280_OSRS_X16 : osrs) - 1);
    };
    uint32_t us = 1250;
    if (osrsT != BME280_OSRS_SKIP) {
        us += 2300 * samples(osrsT);
    }
    if (osrsP != BME280_OSRS_SKIP) {
        us += 2300 * samples(osrsP) + 575;
    }
    if (osrsH != BME280_OSRS_SKIP) {
        us += 2300 * samples(osrsH) + 575;
    }
    return (us + 999) / 1000;
}

float SteamiBME280Core::altitude(float seaLevelHpa) {
    return altitudeFromPressure(pressureHpa(), seaLevelHpa);
}

float SteamiBME280Core::dewPoint() {
    ReadResult r = read();
    return dewPointFrom(r.temperature, r.humidity);
}

float SteamiBME280Core::altitudeFromPressure(float pressureHpa, float seaLevelHpa) {
    if (isnan(pressureHpa) || seaLevelHpa <= 0.0f) {
        return NAN;
    }
    return 44330.0f * (1.0f - powf(pressureHpa / seaLevelHpa, 0.1903f));
}

float SteamiBME280Core::dewPointFrom(float temperatureC, float humidityPct) {
    constexpr float A = 17.625f;
    constexpr float B = 243.04f;
    constexpr float MIN_HUMIDITY = 0.01f;

    // logf() needs a strictly positive argument — clamp dry readings.
    float rh = humidityPct < MIN_HUMIDITY ? MIN_HUMIDITY : humidityPct;
    float gamma = logf(rh / 100.0f) + (A * temperatureC) / (B + temperatureC);
    return (B * gamma) / (A - gamma);
}

void SteamiBME280Core::setTemperatureOffset(float offset) {
    _tempGain = 1.0f;
    _tempOffset = offset;
}

bool SteamiBME280Core::calibrateTemperature(float refLow, float measLow, float refHigh,
                                            float measHigh) {
    const float span = measHigh - measLow;
    if (span == 0.0f) {
        return false;
    }
    _tempGain = (refHigh - refLow) / span;
    _tempOffset = refLow - _tempGain * measLow;
    return true;
}

uint8_t SteamiBME280Core::readReg(uint8_t reg) {
    uint8_t value = 0;
    readRegs(reg, &value, 1);
    return value;
}

void SteamiBME280Core::writeReg(uint8_t reg, uint8_t value) {
    i2cWrite(reg, &value, 1);
}

bool SteamiBME280Core::readRegs(uint8_t reg, uint8_t* buf, size_t len) {
    return i2cRead(reg, buf, len);
}

bool SteamiBME280Core::readStatus(uint8_t& value) {
    return readRegs(BME280_REG_STATUS, &value, 1);
}

bool SteamiBME280Core::waitBoot() {
    for (uint8_t waited = 0; waited <= BME280_BOOT_TIMEOUT_MS; waited += 5) {
        uint8_t st;
        if (readStatus(st) && (st & BME280_STATUS_IM_UPDATE) == 0) {
            return true;
        }
        steamiSleepMs(5);
    }
    return false;
}

bool SteamiBME280Core::loadCalibration() {
    uint8_t tp[BME280_CALIB_TP_SIZE];
    uint8_t hum[BME280_CALIB_H_SIZE];
    if (!readRegs(BME280_REG_CALIB_TEMP_PRESS, tp, sizeof(tp)) ||
        !readRegs(BME280_REG_CALIB_HUM, hum, sizeof(hum))) {
        return false;
    }
    auto u16 = [&tp](size_t i) -> uint16_t {
        return static_cast<uint16_t>(tp[i] | (tp[i + 1] << 8));
    };
    _digT1 = u16(0);
    _digT2 = static_cast<int16_t>(u16(2));
    _digT3 = static_cast<int16_t>(u16(4));
    _digP1 = u16(6);
    _digP2 = static_cast<int16_t>(u16(8));
    _digP3 = static_cast<int16_t>(u16(10));
    _digP4 = static_cast<int16_t>(u16(12));
    _digP5 = static_cast<int16_t>(u16(14));
    _digP6 = static_cast<int16_t>(u16(16));
    _digP7 = static_cast<int16_t>(u16(18));
    _digP8 = static_cast<int16_t>(u16(20));
    _digP9 = static_cast<int16_t>(u16(22));
    // tp[24] is reserved.
    _digH1 = tp[25];

    _digH2 = static_cast<int16_t>(hum[0] | (hum[1] << 8));
    _digH3 = hum[2];
    // H4 and H5 are 12-bit signed values that share register 0xE5.
    int16_t h4 = static_cast<int16_t>((hum[3] << 4) | (hum[4] & 0x0F));
    int16_t h5 = static_cast<int16_t>((hum[4] >> 4) | (hum[5] << 4));
    _digH4 = h4 > 2047 ? h4 - 4096 : h4;
    _digH5 = h5 > 2047 ? h5 - 4096 : h5;
    _digH6 = static_cast<int8_t>(hum[6]);

    _tFine = 0;
    return true;
}

void SteamiBME280Core::configureDefault() {
    // Sleep first: CONFIG writes can be ignored while the chip is converting.
    writeReg(BME280_REG_CTRL_MEAS, BME280_MODE_SLEEP);
    writeReg(BME280_REG_CONFIG, 0x00);  // standby 0.5 ms, IIR filter off
    // CTRL_HUM is only latched by the CTRL_MEAS write that follows.
    writeReg(BME280_REG_CTRL_HUM, BME280_OSRS_X1);
    writeReg(BME280_REG_CTRL_MEAS, (BME280_OSRS_X1 << BME280_OSRS_T_SHIFT) |
                                       (BME280_OSRS_X1 << BME280_OSRS_P_SHIFT) | BME280_MODE_SLEEP);
    _oneShotPending = false;
}

void SteamiBME280Core::writeConfig(uint8_t mask, uint8_t shift, uint8_t value) {
    // The chip may ignore CONFIG writes in normal mode: drop to sleep for
    // the write and restore the previous CTRL_MEAS afterwards.
    uint8_t ctrl;
    if (!readRegs(BME280_REG_CTRL_MEAS, &ctrl, 1)) {
        return;
    }
    bool normal = (ctrl & BME280_MODE_MASK) == BME280_MODE_NORMAL;
    if (normal) {
        writeReg(BME280_REG_CTRL_MEAS, ctrl & ~BME280_MODE_MASK);
    }
    uint8_t config;
    if (readRegs(BME280_REG_CONFIG, &config, 1)) {
        config = (config & ~(mask << shift)) | ((value & mask) << shift);
        writeReg(BME280_REG_CONFIG, config);
    }
    if (normal) {
        writeReg(BME280_REG_CTRL_MEAS, ctrl);
    }
}

// CTRL_MEAS also holds the oversampling: after a failed read, writing it back would disable the
// channels.
bool SteamiBME280Core::setMode(uint8_t mode) {
    uint8_t ctrl;
    if (!readRegs(BME280_REG_CTRL_MEAS, &ctrl, 1)) {
        return false;
    }
    ctrl = (ctrl & ~BME280_MODE_MASK) | mode;
    return i2cWrite(BME280_REG_CTRL_MEAS, &ctrl, 1);
}

bool SteamiBME280Core::startForced() {
    // CTRL_HUM, STATUS and CTRL_MEAS in one burst.
    uint8_t regs[BME280_REG_CTRL_MEAS - BME280_REG_CTRL_HUM + 1];
    if (!readRegs(BME280_REG_CTRL_HUM, regs, sizeof(regs))) {
        return false;
    }
    uint8_t ctrl = regs[BME280_REG_CTRL_MEAS - BME280_REG_CTRL_HUM];
    _oneShotDurationMs = measurementTimeMs(ctrl, regs[0]);
    ctrl = (ctrl & ~BME280_MODE_MASK) | BME280_MODE_FORCED;
    if (!i2cWrite(BME280_REG_CTRL_MEAS, &ctrl, 1)) {
        return false;
    }
    _oneShotStartMs = steamiMillis();
    return true;
}

bool SteamiBME280Core::isSleeping() {
    // A failed read is not "sleeping", as in conversionIdle().
    uint8_t ctrl;
    return readRegs(BME280_REG_CTRL_MEAS, &ctrl, 1) &&
           (ctrl & BME280_MODE_MASK) == BME280_MODE_SLEEP;
}

bool SteamiBME280Core::conversionIdle() {
    // A failed STATUS read is not "idle" (0x00 would read as idle): the
    // caller's poll then times out and the read returns NAN.
    uint8_t st;
    return readStatus(st) && (st & BME280_STATUS_MEASURING) == 0;
}

bool SteamiBME280Core::oneShotDone() {
    // MEASURING may lag the trigger, so an idle STATUS alone does not mean
    // the forced conversion is over. Also require the nominal duration to
    // have elapsed and the mode bits to be back to sleep: the chip clears
    // them by itself at the end of a forced conversion.
    if (steamiMillis() - _oneShotStartMs < _oneShotDurationMs) {
        return false;
    }
    return conversionIdle() && isSleeping();
}

bool SteamiBME280Core::waitMeasurement(bool settle) {
    // Right after a trigger, let the conversion run for its nominal
    // duration before polling (the MEASURING flag may lag the trigger).
    // The poll has a 2x margin so slow oversampling settings never time
    // out spuriously.
    uint32_t nominal = _oneShotDurationMs;
    if (settle) {
        steamiSleepMs(nominal);
    }
    uint32_t timeout = nominal * 2 + 10;
    uint32_t start = steamiMillis();
    while (steamiMillis() - start < timeout) {
        if (dataReady()) {
            return true;
        }
        steamiSleepMs(1);
    }
    return false;
}

bool SteamiBME280Core::ensureData(bool& measured) {
    measured = true;
    if (_oneShotPending) {
        // Sleep through what is left of the nominal conversion time, then
        // poll dataReady(), which still applies the one-shot conditions.
        uint32_t elapsed = steamiMillis() - _oneShotStartMs;
        if (elapsed < _oneShotDurationMs) {
            steamiSleepMs(_oneShotDurationMs - elapsed);
        }
        bool ok = waitMeasurement(false);
        _oneShotPending = false;
        return ok;
    }
    uint8_t ctrl;
    if (!readRegs(BME280_REG_CTRL_MEAS, &ctrl, 1)) {
        return false;
    }
    if ((ctrl & BME280_MODE_MASK) == BME280_MODE_SLEEP) {
        return startForced() && waitMeasurement();
    }
    measured = false;  // continuous mode: nothing says that the first measure is over
    return true;
}

SteamiBME280Core::ReadResult SteamiBME280Core::readData(bool measured) {
    // One burst from CTRL_HUM to the end of the data: the oversampling tells the disabled channels.
    uint8_t regs[BME280_REG_DATA_START - BME280_REG_CTRL_HUM + BME280_DATA_BLOCK_SIZE];
    if (!readRegs(BME280_REG_CTRL_HUM, regs, sizeof(regs))) {
        return {NAN, NAN, NAN};
    }
    const uint8_t ctrlMeas = regs[BME280_REG_CTRL_MEAS - BME280_REG_CTRL_HUM];
    const bool hasHum = (regs[0] & BME280_OSRS_MASK) != BME280_OSRS_SKIP;
    const bool hasTemp = ((ctrlMeas >> BME280_OSRS_T_SHIFT) & BME280_OSRS_MASK) != BME280_OSRS_SKIP;
    const bool hasPress =
        ((ctrlMeas >> BME280_OSRS_P_SHIFT) & BME280_OSRS_MASK) != BME280_OSRS_SKIP;

    const uint8_t* d = &regs[BME280_REG_DATA_START - BME280_REG_CTRL_HUM];
    int32_t rawPress =
        (static_cast<int32_t>(d[0]) << 12) | (static_cast<int32_t>(d[1]) << 4) | (d[2] >> 4);
    int32_t rawTemp =
        (static_cast<int32_t>(d[3]) << 12) | (static_cast<int32_t>(d[4]) << 4) | (d[5] >> 4);
    int32_t rawHum = (static_cast<int32_t>(d[6]) << 8) | d[7];

    ReadResult result = {NAN, NAN, NAN};
    // Without a temperature there is no t_fine: nothing can be compensated.
    if (!hasTemp) {
        return result;
    }
    // The reset values are also normal measures: only all of them at once, in continuous mode, mean
    // that the chip has not measured anything yet.
    if (!measured && rawTemp == BME280_RAW_SKIPPED_20BIT && rawPress == BME280_RAW_SKIPPED_20BIT &&
        rawHum == BME280_RAW_SKIPPED_16BIT) {
        return result;
    }

    float tempC = static_cast<float>(compensateTemperature(rawTemp)) / 100.0f;
    result.temperature = _tempGain * tempC + _tempOffset;
    if (hasPress) {
        result.pressure = static_cast<float>(compensatePressure(rawPress)) / 25600.0f;
    }
    if (hasHum) {
        result.humidity = static_cast<float>(compensateHumidity(rawHum)) / 1024.0f;
    }
    return result;
}

// Compensation formulas: Bosch BME280 datasheet, section 4.2.3 (integer
// versions, 64-bit for the pressure), as in the MicroPython driver.
//
// The datasheet left-shifts values that can be negative (var1, and the signed
// calibration words P2, P4, P5, P7 and H4). A left shift of a negative value is
// undefined behaviour before C++20, so these shifts are written as
// multiplications by the same power of two: the results are identical.

// Returns the temperature in hundredths of a degree Celsius and updates _tFine.
int32_t SteamiBME280Core::compensateTemperature(int32_t rawTemp) {
    int32_t t1 = static_cast<int32_t>(_digT1);
    int32_t var1 = (((rawTemp >> 3) - (t1 << 1)) * static_cast<int32_t>(_digT2)) >> 11;
    int32_t diff = (rawTemp >> 4) - t1;
    int32_t var2 = (((diff * diff) >> 12) * static_cast<int32_t>(_digT3)) >> 14;
    _tFine = var1 + var2;
    return (_tFine * 5 + 128) >> 8;
}

// Returns the pressure in Pa as an unsigned Q24.8 fixed-point value.
uint32_t SteamiBME280Core::compensatePressure(int32_t rawPress) {
    int64_t var1 = static_cast<int64_t>(_tFine) - 128000;
    int64_t var2 = var1 * var1 * _digP6;
    var2 = var2 + var1 * _digP5 * (int64_t{1} << 17);
    var2 = var2 + static_cast<int64_t>(_digP4) * (int64_t{1} << 35);
    var1 = ((var1 * var1 * _digP3) >> 8) + var1 * _digP2 * (int64_t{1} << 12);
    var1 = (((static_cast<int64_t>(1) << 47) + var1) * _digP1) >> 33;
    if (var1 == 0) {
        return 0;  // avoid a division by zero with blank calibration data
    }
    int64_t p = 1048576 - rawPress;
    p = (((p << 31) - var2) * 3125) / var1;
    var1 = (static_cast<int64_t>(_digP9) * (p >> 13) * (p >> 13)) >> 25;
    var2 = (static_cast<int64_t>(_digP8) * p) >> 19;
    p = ((p + var1 + var2) >> 8) + static_cast<int64_t>(_digP7) * (int64_t{1} << 4);
    return static_cast<uint32_t>(p);
}

// Returns the relative humidity in %RH as an unsigned Q22.10 fixed-point value.
uint32_t SteamiBME280Core::compensateHumidity(int32_t rawHum) {
    int32_t v = _tFine - 76800;
    v = (((((rawHum << 14) - static_cast<int32_t>(_digH4) * (1 << 20) -
            (static_cast<int32_t>(_digH5) * v)) +
           16384) >>
          15) *
         (((((((v * static_cast<int32_t>(_digH6)) >> 10) *
              (((v * static_cast<int32_t>(_digH3)) >> 11) + 32768)) >>
             10) +
            2097152) *
               static_cast<int32_t>(_digH2) +
           8192) >>
          14));
    v = v - (((((v >> 15) * (v >> 15)) >> 7) * static_cast<int32_t>(_digH1)) >> 4);
    v = v < 0 ? 0 : v;
    v = v > 419430400 ? 419430400 : v;
    return static_cast<uint32_t>(v >> 12);
}
