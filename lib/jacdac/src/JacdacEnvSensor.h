// SPDX-License-Identifier: GPL-3.0-or-later
// Env Sensor of the KittenBot Jacdac kit B: temperature and humidity.
#pragma once

#include "JacdacSensorModule.h"

class JacdacTemperatureService : public JacdacSensorService {
   public:
    JacdacTemperatureService() : JacdacSensorService(0x1421BAC7) {}
    /// Temperature in degrees Celsius, NAN without an answer.
    float temperature();
};

class JacdacHumidityService : public JacdacSensorService {
   public:
    JacdacHumidityService() : JacdacSensorService(0x16C810B8) {}
    /// Relative humidity in percent, NAN without an answer.
    float humidity();
};

class JacdacEnvSensor : public JacdacSensorModule {
   public:
    explicit JacdacEnvSensor(int number = 0)
        : JacdacSensorModule("Env sensor", "JacdacEnvSensor", _list, 2, number) {}

    /// Temperature in degrees Celsius, NAN without the module.
    float temperature();
    /// Relative humidity in percent, NAN without the module.
    float humidity();

   private:
    JacdacTemperatureService _temperature;
    JacdacHumidityService _humidity;
    JacdacService* _list[2] = {&_temperature, &_humidity};
};
