// SPDX-License-Identifier: GPL-3.0-or-later
// Light Sensor of the KittenBot Jacdac kit A.
#pragma once

#include "JacdacSensorModule.h"

class JacdacLightLevelService : public JacdacSensorService {
   public:
    JacdacLightLevelService() : JacdacSensorService(0x17DC9A1C) {}
    /// Light level in percent (0 to 100), NAN without an answer.
    float lightLevel();
};

class JacdacLightSensor : public JacdacModule {
   public:
    explicit JacdacLightSensor(int number = 0)
        : JacdacModule("Light sensor", "JacdacLightSensor", _list, 1, nullptr, 0, number) {}

    /// Light level in percent (0 to 100), NAN without the module.
    float lightLevel();

   private:
    JacdacLightLevelService _light;
    JacdacService* _list[1] = {&_light};
};
