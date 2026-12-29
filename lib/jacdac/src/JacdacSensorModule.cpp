// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacSensorModule.h"

#include <string.h>

namespace {
constexpr uint16_t REG_INTENSITY = 0x001;  // 1: measure, 0: sleep
constexpr uint16_t REG_STATUS = 0x103;     // 0: ready, 1: initializing, 3: sleeping
constexpr uint32_t STEP_MS = 20;
const uint8_t ON = 1;
const JacdacWrite WAKE = {&ON, JACDAC_SET | REG_INTENSITY, 1};
}  // namespace

bool JacdacSensorService::wakeUp() {
    const bool ok = set(REG_INTENSITY, &ON, 1);
    // The bus writes it again by itself if this module restarts, and now if it did not
    // acknowledge it.
    Jacdac.keepState(_state, deviceId(), index(), serviceClass(), &WAKE, 1, ok);
    return ok;
}

int JacdacSensorService::status() {
    uint8_t told[4];
    uint8_t len = sizeof(told);
    return get(REG_STATUS, told, len) && len > 0 ? told[0] : -1;
}

bool JacdacSensorService::ready() {
    const int code = status();
    _told = code >= 0;
    _ready = code <= 0;
    return _ready;
}

void JacdacSensorService::askFirstReading() {
    command(JACDAC_GET | JACDAC_REG_READING);  // the answer is dropped
}

bool JacdacSensorService::reading(uint8_t* out, uint8_t& len) {
    return _ready && get(JACDAC_REG_READING, out, len);
}

void JacdacSensorModule::forgetWrites() {
    for (uint8_t i = 0; i < _sensorCount; i++) {
        Jacdac.dropState(sensor(i)._state);
    }
}

JacdacSensorModule::Zero JacdacSensorModule::zeroOf(JacdacSensorService& service) {
    const int status = service.status();
    if (status == 0) {
        return Zero::MEASURED;
    }
    if (status > 0 && isConfigured()) {  // it restarted, its announce is to come
        reconfigure();
        if (bind() && isConfigured()) {
            _wokenAhead = true;
            memcpy(_wokenId, boundId(), JACDAC_ID_SIZE);
            return Zero::WOKEN;
        }
    }
    return Zero::NONE;
}

bool JacdacSensorModule::configure() {
    const bool ahead = _wokenAhead && memcmp(_wokenId, boundId(), JACDAC_ID_SIZE) == 0;
    _wokenAhead = false;
    if (ahead) {  // the announce of the restart: does it already measure?
        uint8_t i = 0;
        while (i < _sensorCount && sensor(i).status() == 0) {
            i++;
        }
        if (i == _sensorCount) {
            return true;
        }
    }
    const uint32_t start = millis();
    for (uint8_t i = 0; i < _sensorCount; i++) {
        if (!sensor(i).wakeUp()) {
            return false;
        }
    }
    for (uint8_t i = 0; i < _sensorCount; i++) {
        while (!sensor(i).ready()) {
            if (millis() - start > JACDAC_WAKE_MS) {
                for (uint8_t j = i + 1; j < _sensorCount; j++) {
                    sensor(j)._ready = false;  // not asked
                }
                return false;  // tried again at the next call
            }
            // The Env Sensor stays "initializing" until a reading is asked.
            sensor(i).askFirstReading();
            delay(STEP_MS);
        }
    }
    const uint32_t spent = millis() - start;
    delay(spent + STEP_MS < JACDAC_SETTLE_MS ? JACDAC_SETTLE_MS - spent : STEP_MS);
    return true;
}
