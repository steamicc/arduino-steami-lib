// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacEnvSensor.h"

#include <math.h>
#include <string.h>

float JacdacTemperatureService::temperature() {
    int32_t value;  // i22.10
    uint8_t reply[sizeof(value)];
    uint8_t len = sizeof(reply);
    if (!get(JACDAC_REG_READING, reply, len) || len < sizeof(reply)) {
        return NAN;
    }
    memcpy(&value, reply, sizeof(value));
    return static_cast<float>(value) / 1024.0f;
}

float JacdacHumidityService::humidity() {
    uint32_t value;  // u22.10
    uint8_t reply[sizeof(value)];
    uint8_t len = sizeof(reply);
    if (!get(JACDAC_REG_READING, reply, len) || len < sizeof(reply)) {
        return NAN;
    }
    memcpy(&value, reply, sizeof(value));
    return static_cast<float>(value) / 1024.0f;
}

float JacdacEnvSensor::temperature() {
    return bind() ? _temperature.temperature() : NAN;
}

float JacdacEnvSensor::humidity() {
    return bind() ? _humidity.humidity() : NAN;
}
