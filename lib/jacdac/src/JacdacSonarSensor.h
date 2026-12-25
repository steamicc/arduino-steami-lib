// SPDX-License-Identifier: GPL-3.0-or-later
// Sonar Sensor of the Climate Action Kit (Forward Education).
#pragma once

#include "JacdacUltrasonicSensor.h"  // JacdacDistanceService

class JacdacSonarSensor : public JacdacSensorModule {
   public:
    explicit JacdacSonarSensor(int number = 0)
        : JacdacSensorModule("Sonar sensor", "JacdacSonarSensor", _list, 1, number) {}

    /// Distance in centimetres (MakeCode gives metres), NAN without the module.
    float distance();

   private:
    JacdacDistanceService _distance;
    JacdacService* _list[1] = {&_distance};
};
