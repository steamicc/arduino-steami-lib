// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacLightSensor.h"

#include <math.h>

float JacdacLightLevelService::lightLevel() {
    uint8_t reply[2];
    uint8_t len = sizeof(reply);
    if (!get(JACDAC_REG_READING, reply, len) || len < 2) {  // reading, u0.16
        return NAN;
    }
    return (reply[0] | reply[1] << 8) * 100.0f / 65535.0f;
}

float JacdacLightSensor::lightLevel() {
    return bind() ? _light.lightLevel() : NAN;
}
