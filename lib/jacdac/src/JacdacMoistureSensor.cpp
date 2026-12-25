// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacMoistureSensor.h"

#include <math.h>

float JacdacSoilMoistureService::moisture() {
    uint8_t reply[2];
    uint8_t len = sizeof(reply);
    if (!get(JACDAC_REG_READING, reply, len) || len < sizeof(reply)) {  // moisture, u0.16
        return NAN;
    }
    return (reply[0] | reply[1] << 8) * 100.0f / 65535.0f;
}

float JacdacMoistureSensor::moisture() {
    return bind() ? _soil.moisture() : NAN;
}
