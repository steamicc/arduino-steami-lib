// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacSolarSensor.h"

#include <math.h>

float JacdacSolarSensor::lightLevel() {
    return measure(_light, &JacdacLightLevelService::lightLevel);
}
