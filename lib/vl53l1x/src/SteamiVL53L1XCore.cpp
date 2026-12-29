// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiVL53L1XCore.h"

#include <SteamiTime.h>
#include <string.h>

const uint8_t SteamiVL53L1XCore::DEFAULT_CONFIG[] = {
    0x00,  // 0x2d : fast plus mode disabled
    0x00,  // 0x2e : bit 0 if I2C pulled up at 1.8V
    0x00,  // 0x2f : bit 0 if GPIO pulled up at 1.8V
    0x01,  // 0x30 : set bit 4 to 0 for active high interrupt
    0x02,  // 0x31 : bit 1 = interrupt depending on the polarity
    0x00,  // 0x32 : not user-modifiable
    0x02,  // 0x33 : not user-modifiable
    0x08,  // 0x34 : not user-modifiable
    0x00,  // 0x35 : not user-modifiable
    0x08,  // 0x36 : not user-modifiable
    0x10,  // 0x37 : not user-modifiable
    0x01,  // 0x38 : not user-modifiable
    0x01,  // 0x39 : not user-modifiable
    0x00,  // 0x3a : not user-modifiable
    0x00,  // 0x3b : not user-modifiable
    0x00,  // 0x3c : not user-modifiable
    0x00,  // 0x3d : not user-modifiable
    0xFF,  // 0x3e : not user-modifiable
    0x00,  // 0x3f : not user-modifiable
    0x0F,  // 0x40 : not user-modifiable
    0x00,  // 0x41 : not user-modifiable
    0x00,  // 0x42 : not user-modifiable
    0x00,  // 0x43 : not user-modifiable
    0x00,  // 0x44 : not user-modifiable
    0x00,  // 0x45 : not user-modifiable
    0x20,  // 0x46 : interrupt configuration 0x20 = new sample ready
    0x0B,  // 0x47 : not user-modifiable
    0x00,  // 0x48 : not user-modifiable
    0x00,  // 0x49 : not user-modifiable
    0x02,  // 0x4a : not user-modifiable
    0x0A,  // 0x4b : not user-modifiable
    0x21,  // 0x4c : not user-modifiable
    0x00,  // 0x4d : not user-modifiable
    0x00,  // 0x4e : not user-modifiable
    0x05,  // 0x4f : not user-modifiable
    0x00,  // 0x50 : not user-modifiable
    0x00,  // 0x51 : not user-modifiable
    0x00,  // 0x52 : not user-modifiable
    0x00,  // 0x53 : not user-modifiable
    0xC8,  // 0x54 : not user-modifiable
    0x00,  // 0x55 : not user-modifiable
    0x00,  // 0x56 : not user-modifiable
    0x38,  // 0x57 : not user-modifiable
    0xFF,  // 0x58 : not user-modifiable
    0x01,  // 0x59 : not user-modifiable
    0x00,  // 0x5a : not user-modifiable
    0x08,  // 0x5b : not user-modifiable
    0x00,  // 0x5c : not user-modifiable
    0x00,  // 0x5d : not user-modifiable
    0x01,  // 0x5e : not user-modifiable
    0xDB,  // 0x5f : not user-modifiable
    0x0F,  // 0x60 : not user-modifiable
    0x01,  // 0x61 : not user-modifiable
    0xF1,  // 0x62 : not user-modifiable
    0x0D,  // 0x63 : not user-modifiable
    0x01,  // 0x64 : Sigma threshold MSB
    0x68,  // 0x65 : Sigma threshold LSB
    0x00,  // 0x66 : Min count Rate MSB
    0x80,  // 0x67 : Min count Rate LSB
    0x08,  // 0x68 : not user-modifiable
    0xB8,  // 0x69 : not user-modifiable
    0x00,  // 0x6a : not user-modifiable
    0x00,  // 0x6b : not user-modifiable
    0x00,  // 0x6c : Intermeasurement period MSB
    0x00,  // 0x6d : Intermeasurement period
    0x0F,  // 0x6e : Intermeasurement period
    0x89,  // 0x6f : Intermeasurement period LSB
    0x00,  // 0x70 : not user-modifiable
    0x00,  // 0x71 : not user-modifiable
    0x00,  // 0x72 : distance threshold high MSB
    0x00,  // 0x73 : distance threshold high LSB
    0x00,  // 0x74 : distance threshold low MSB
    0x00,  // 0x75 : distance threshold low LSB
    0x00,  // 0x76 : not user-modifiable
    0x01,  // 0x77 : not user-modifiable
    0x0F,  // 0x78 : not user-modifiable
    0x0D,  // 0x79 : not user-modifiable
    0x0E,  // 0x7a : not user-modifiable
    0x0E,  // 0x7b : not user-modifiable
    0x00,  // 0x7c : not user-modifiable
    0x00,  // 0x7d : not user-modifiable
    0x02,  // 0x7e : not user-modifiable
    0xC7,  // 0x7f : ROI center
    0xFF,  // 0x80 : XY ROI (X=Width, Y=Height)
    0x9B,  // 0x81 : not user-modifiable
    0x00,  // 0x82 : not user-modifiable
    0x00,  // 0x83 : not user-modifiable
    0x00,  // 0x84 : not user-modifiable
    0x01,  // 0x85 : not user-modifiable
    0x01,  // 0x86 : clear interrupt
    0x40,  // 0x87 : start ranging
};

// The values below and those of setContinuous() come from VL53L1X_api.c of the VL53L1X ULD driver
// of STMicroelectronics (VL53L1X_SetTimingBudgetInMs() and VL53L1X_SetDistanceMode()), dual
// licensed, used here under the BSD license:
//
// Copyright (c) 2017, STMicroelectronics - All Rights Reserved
//
// License terms: BSD 3-clause "New" or "Revised" License.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met:
//
// 1. Redistributions of source code must retain the above copyright notice, this
// list of conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above copyright notice,
// this list of conditions and the following disclaimer in the documentation
// and/or other materials provided with the distribution.
//
// 3. Neither the name of the copyright holder nor the names of its contributors
// may be used to endorse or promote products derived from this software
// without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
// FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
// CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
// OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

namespace {

constexpr uint16_t MAX_PERIOD_MS = 1000;
constexpr uint32_t CONTINUOUS_TIMEOUT_MS = 2000;  // the longest period is 1 s

struct Budget {
    uint16_t ms;
    uint16_t longTimeouts[2];  // range timeouts A and B; 0: not in long mode
    uint16_t shortTimeouts[2];
};
constexpr Budget BUDGETS[] = {
    {15, {0x0000, 0x0000}, {0x001D, 0x0027}},  {20, {0x001E, 0x0022}, {0x0051, 0x006E}},
    {33, {0x0060, 0x006E}, {0x00D6, 0x006E}},  {50, {0x00AD, 0x00C6}, {0x01AE, 0x01E8}},
    {100, {0x01CC, 0x01EA}, {0x02E1, 0x0388}}, {200, {0x02D9, 0x02F8}, {0x03E1, 0x0496}},
    {500, {0x048F, 0x04A4}, {0x0591, 0x05C1}},
};

struct ModeSettings {
    uint8_t phasecalTimeout;
    uint8_t vcselPeriodA;
    uint8_t vcselPeriodB;
    uint8_t validPhaseHigh;
    uint8_t sdConfig[4];  // SD windows, then initial phases
};
constexpr ModeSettings LONG_MODE = {0x0A, 0x0F, 0x0D, 0xB8, {0x0F, 0x0D, 0x0E, 0x0E}};
constexpr ModeSettings SHORT_MODE = {0x14, 0x07, 0x05, 0x38, {0x07, 0x05, 0x06, 0x06}};

}  // namespace

bool SteamiVL53L1XCore::begin() {
    reset();
    steamiSleepMs(100);

    if (deviceId() != VL53L1X_DEVICE_ID) {
        return false;
    }

    writeRegBytes(REG_DEFAULT_CONFIG_START, DEFAULT_CONFIG, sizeof(DEFAULT_CONFIG));
    writeReg16(REG_RANGE_CONFIG_VCSEL_PERIOD_A, readReg16(REG_RESULT_OSC_CALIBRATE_VAL) * 4);
    steamiSleepMs(200);
    return true;
}

bool SteamiVL53L1XCore::writeReg(uint16_t reg, uint8_t value) {
    return writeRegBytes(reg, &value, 1);
}

void SteamiVL53L1XCore::writeReg16(uint16_t reg, uint16_t value) {
    const uint8_t bytes[] = {static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value)};
    writeRegBytes(reg, bytes, sizeof(bytes));
}

uint8_t SteamiVL53L1XCore::readReg(uint16_t reg) {
    uint8_t value;
    readRegs(reg, &value, 1);
    return value;
}

uint16_t SteamiVL53L1XCore::readReg16(uint16_t reg) {
    uint8_t bytes[2];
    readRegs(reg, bytes, sizeof(bytes));
    return static_cast<uint16_t>((bytes[0] << 8) | bytes[1]);
}

bool SteamiVL53L1XCore::readRegs(uint16_t reg, uint8_t* buf, size_t len) {
    const uint8_t address[] = {static_cast<uint8_t>(reg >> 8), static_cast<uint8_t>(reg)};
    if (i2cSend(address, sizeof(address), false) && i2cReceive(buf, len) == len) {
        return true;
    }
    memset(buf, 0, len);
    return false;
}

bool SteamiVL53L1XCore::writeRegBytes(uint16_t reg, const uint8_t* data, size_t len) {
    bool ok = true;
    // The Wire library of some Arduino boards holds 32 bytes, register included.
    constexpr size_t MAX_DATA_PER_FRAME = 30;
    uint8_t frame[2 + MAX_DATA_PER_FRAME];
    size_t offset = 0;
    while (offset < len) {
        const size_t chunk =
            (len - offset > MAX_DATA_PER_FRAME) ? MAX_DATA_PER_FRAME : (len - offset);
        const uint16_t start = static_cast<uint16_t>(reg + offset);
        frame[0] = static_cast<uint8_t>(start >> 8);
        frame[1] = static_cast<uint8_t>(start);
        memcpy(frame + 2, data + offset, chunk);
        ok = i2cSend(frame, 2 + chunk) && ok;
        offset += chunk;
    }
    return ok;
}

uint16_t SteamiVL53L1XCore::deviceId() {
    return readReg16(REG_MODEL_ID);
}

void SteamiVL53L1XCore::reset() {
    _continuous = _running = false;
    _budgetMs = DEFAULT_BUDGET_MS;
    writeReg(REG_SOFT_RESET, SOFT_RESET_ASSERT);
    steamiSleepMs(100);
    writeReg(REG_SOFT_RESET, SOFT_RESET_RELEASE);
}

void SteamiVL53L1XCore::powerOff() {
    _continuous = _running = false;
    writeReg(REG_SOFT_RESET, SOFT_RESET_ASSERT);
}

void SteamiVL53L1XCore::powerOn() {
    writeReg(REG_SOFT_RESET, SOFT_RESET_RELEASE);
    steamiSleepMs(100);
}

void SteamiVL53L1XCore::startRanging() {
    writeReg(REG_SYSTEM_START, RANGING_START);
    _running = _continuous;
}

void SteamiVL53L1XCore::stopRanging() {
    writeReg(REG_SYSTEM_START, RANGING_STOP);
    _running = false;
}

bool SteamiVL53L1XCore::setFast() {
    return setContinuous(33, 38, DistanceMode::SHORT);
}

bool SteamiVL53L1XCore::setContinuous(uint16_t budgetMs, uint16_t periodMs, DistanceMode mode) {
    const bool isShort = mode == DistanceMode::SHORT;
    const uint16_t* timeouts = nullptr;
    for (const Budget& budget : BUDGETS) {
        if (budget.ms == budgetMs) {
            timeouts = isShort ? budget.shortTimeouts : budget.longTimeouts;
        }
    }
    if (periodMs == 0) {
        periodMs = budgetMs + 5;
    }
    if (timeouts == nullptr || timeouts[0] == 0 || periodMs < budgetMs ||
        periodMs > MAX_PERIOD_MS) {
        return false;
    }
    const ModeSettings& settings = isShort ? SHORT_MODE : LONG_MODE;
    const uint8_t range[] = {static_cast<uint8_t>(timeouts[0] >> 8),
                             static_cast<uint8_t>(timeouts[0]),
                             settings.vcselPeriodA,
                             static_cast<uint8_t>(timeouts[1] >> 8),
                             static_cast<uint8_t>(timeouts[1]),
                             settings.vcselPeriodB};

    _continuous = _running = false;
    if (!writeReg(REG_SYSTEM_START, RANGING_STOP)) {
        return false;
    }
    // The measure in progress may end all the same: it would be the first distance given.
    steamiSleepMs(_budgetMs + 10);
    _budgetMs = budgetMs;
    uint8_t clock[2];
    // The end of VL53L1X_SensorInit() (a shorter voltage calibration, from the previous one), then
    // the distance mode and the timing budget.
    if (!writeReg(REG_VHV_TIMEOUT_LOOP_BOUND, 0x09) || !writeReg(REG_VHV_START, 0x00) ||
        !writeReg(REG_PHASECAL_TIMEOUT, settings.phasecalTimeout) ||
        !writeReg(REG_VALID_PHASE_HIGH, settings.validPhaseHigh) ||
        !writeRegBytes(REG_RANGE_TIMEOUT_A, range, sizeof(range)) ||
        !writeRegBytes(REG_SD_CONFIG_WOI, settings.sdConfig, sizeof(settings.sdConfig)) ||
        !readRegs(REG_OSC_CALIBRATE_VAL, clock, sizeof(clock))) {
        return false;
    }
    // VL53L1X_SetInterMeasurementInMs(): the clock of the period, + 7.5 %
    const uint32_t ticks = ((clock[0] << 8) | clock[1]) & OSC_CALIBRATE_MASK;
    const uint32_t period = ticks * periodMs * 43 / 40;
    const uint8_t bytes[] = {static_cast<uint8_t>(period >> 24), static_cast<uint8_t>(period >> 16),
                             static_cast<uint8_t>(period >> 8), static_cast<uint8_t>(period)};
    // The interrupt is cleared to forget a measure made with the previous settings.
    if (!writeRegBytes(REG_INTERMEASUREMENT_PERIOD, bytes, sizeof(bytes)) || !clearInterrupt() ||
        !writeReg(REG_SYSTEM_START, RANGING_START)) {
        return false;
    }
    _continuous = _running = true;
    return true;
}

bool SteamiVL53L1XCore::dataReady() {
    bool polarity = (readReg(REG_GPIO_HV_MUX_CTRL) & GPIO_HV_MUX_CTRL_POLARITY) != 0;
    uint8_t readyVal = polarity ? 0 : 1;
    return (readReg(REG_GPIO_TIO_HV_STATUS) & GPIO_TIO_HV_STATUS_DATA_READY) == readyVal;
}

bool SteamiVL53L1XCore::clearInterrupt() {
    return writeReg(REG_SYSTEM_INTERRUPT_CLEAR, INTERRUPT_CLEAR);
}

bool SteamiVL53L1XCore::waitForNextMeasure() {
    uint8_t mux;
    if (!readRegs(REG_GPIO_HV_MUX_CTRL, &mux, 1)) {
        return false;
    }
    const uint8_t readyVal = (mux & GPIO_HV_MUX_CTRL_POLARITY) != 0 ? 0 : 1;
    const uint32_t start = steamiMillis();
    uint8_t status;
    while (readRegs(REG_GPIO_TIO_HV_STATUS, &status, 1)) {
        if ((status & GPIO_TIO_HV_STATUS_DATA_READY) == readyVal) {
            return true;
        }
        if (steamiMillis() - start >= CONTINUOUS_TIMEOUT_MS) {
            return false;
        }
        steamiSleepMs(1);
    }
    return false;  // no answer
}

bool SteamiVL53L1XCore::ensureData() {
    if (_running) {
        // Another start would lose the measure in progress.
        return waitForNextMeasure();
    }
    if (!dataReady()) {
        startRanging();
        for (uint16_t i = 0; i < 100; i++) {
            if (dataReady()) {
                return true;
            }
            steamiSleepMs(10);
        }
        return false;
    }
    return true;
}

uint16_t SteamiVL53L1XCore::distanceMm() {
    uint16_t value = 0;
    distanceMm(value);
    return value;
}

bool SteamiVL53L1XCore::distanceMm(uint16_t& value) {
    value = 0;
    _rangeStatus = RANGE_STATUS_UNKNOWN;
    if (!ensureData()) {
        return false;
    }
    uint8_t data[RESULT_BLOCK_SIZE];
    const bool ok = readRegs(REG_RESULT_RANGE_STATUS, data, sizeof(data));
    clearInterrupt();
    if (!ok) {
        return false;
    }
    const uint8_t raw = data[0] & RANGE_STATUS_MASK;
    if (raw < sizeof(RANGE_STATUS_FROM_RAW)) {
        _rangeStatus = RANGE_STATUS_FROM_RAW[raw];
    }
    if (_rangeStatus == RANGE_STATUS_VALID) {
        value = static_cast<uint16_t>((data[RESULT_DISTANCE_MSB_OFFSET] << 8) |
                                      data[RESULT_DISTANCE_LSB_OFFSET]);
    }
    return true;
}

uint8_t SteamiVL53L1XCore::rangeStatus() const {
    return _rangeStatus;
}

uint16_t SteamiVL53L1XCore::read() {
    return distanceMm();
}
