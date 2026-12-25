// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacSonarSensor.h"

#include <math.h>
#include <string.h>

float JacdacDistanceService::distance() {
    uint32_t value;  // u16.16, metres
    uint8_t reply[sizeof(value)];
    uint8_t len = sizeof(reply);
    if (!get(JACDAC_REG_READING, reply, len) || len < sizeof(reply)) {
        return NAN;
    }
    memcpy(&value, reply, sizeof(value));
    return static_cast<float>(value) * 100.0f / 65536.0f;
}

float JacdacSonarSensor::distance() {
    return bind() ? _distance.distance() : NAN;
}
