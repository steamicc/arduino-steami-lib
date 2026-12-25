// SPDX-License-Identifier: GPL-3.0-or-later
// Ultrasonic Sensor of the KittenBot Jacdac kit B. It does not stay on the bus of the STeaMi yet:
// it goes silent after a moment, see
// https://github.com/steamicc/micropython-steami-lib/issues/866.
#pragma once

#include "JacdacSensorModule.h"

/// The distance service, shared by the Ultrasonic Sensor and the Sonar Sensor.
class JacdacDistanceService : public JacdacSensorService {
   public:
    JacdacDistanceService() : JacdacSensorService(0x141A6B8A) {}
    /// Distance in centimetres, NAN without an answer.
    float distance();
};

class JacdacUltrasonicSensor : public JacdacSensorModule {
   public:
    explicit JacdacUltrasonicSensor(int number = 0)
        : JacdacSensorModule("Ultrasonic sensor", "JacdacUltrasonicSensor", _list, 1, number) {}

    /// Distance in centimetres, NAN without the module.
    float distance();

   private:
    JacdacDistanceService _distance;
    JacdacService* _list[1] = {&_distance};
};
