// SPDX-License-Identifier: GPL-3.0-or-later
// Solar Sensor of the Climate Action Kit (Forward Education): a light sensor.
#pragma once

#include "JacdacLightSensor.h"
#include "JacdacSensorModule.h"

class JacdacSolarSensor : public JacdacSensorModule {
   public:
    explicit JacdacSolarSensor(int number = 0)
        : JacdacSensorModule("Solar sensor", "JacdacSolarSensor", _list, 1, number) {}

    /// Light level in percent (0 to 100), NAN without the module.
    float lightLevel();

   private:
    JacdacLightLevelService _light;
    JacdacService* _list[1] = {&_light};
};
