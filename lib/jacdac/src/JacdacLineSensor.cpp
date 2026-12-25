// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacLineSensor.h"

#include <math.h>

namespace {
constexpr float BRIGHT = 50;  // percent from which a spot counts as bright
}  // namespace

float JacdacReflectedLightService::brightness() {
    uint8_t reply[2];
    uint8_t len = sizeof(reply);
    if (!reading(reply, len) || len < sizeof(reply)) {  // brightness, u0.16
        return NAN;
    }
    return (reply[0] | reply[1] << 8) * 100.0f / 65535.0f;
}

bool JacdacLineSensor::configure() {
    // Three services of one class: bind() gave each object the index of the first.
    const JacdacDevice* d = Jacdac.find(boundId());
    _found = 0;
    for (uint8_t i = 0; d != nullptr && i < d->serviceCount && _found < SPOTS; i++) {
        if (d->services[i] == _spots[0].serviceClass()) {
            moveService(_spots[_found++], static_cast<uint8_t>(i + 1));
        }
    }
    return JacdacSensorModule::configure();
}

JacdacLineSpots JacdacLineSensor::read() {
    if (!bind()) {
        return {NAN, NAN, NAN};
    }
    const float one = brightness(0), two = brightness(1), three = brightness(2);
    return {one, two, three};
}

bool JacdacLineSensor::isBright(int spot) {
    return spot >= 1 && spot <= SPOTS && bind() &&
           brightness(static_cast<uint8_t>(spot - 1)) >= BRIGHT;
}
