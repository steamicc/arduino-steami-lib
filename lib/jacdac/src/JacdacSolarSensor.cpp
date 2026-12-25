// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacSolarSensor.h"

#include <math.h>

float JacdacSolarSensor::lightLevel() {
    return bind() ? _light.lightLevel() : NAN;
}
