// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacSonarSensor.h"

#include <math.h>

float JacdacSonarSensor::distance() {
    return measure(_distance, &JacdacDistanceService::distance);
}
