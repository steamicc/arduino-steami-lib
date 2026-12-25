// SPDX-License-Identifier: GPL-3.0-or-later
// Moisture Sensor of the Climate Action Kit (Forward Education).
#pragma once

#include "JacdacSensorModule.h"

class JacdacSoilMoistureService : public JacdacSensorService {
   public:
    JacdacSoilMoistureService() : JacdacSensorService(0x1D4AA3B3) {}
    /// Soil moisture in percent, from dry (0) to wet (100), NAN without an answer.
    float moisture();
};

class JacdacMoistureSensor : public JacdacSensorModule {
   public:
    explicit JacdacMoistureSensor(int number = 0)
        : JacdacSensorModule("Moisture sensor", "JacdacMoistureSensor", _list, 1, number) {}

    /// Soil moisture in percent, from dry (0) to wet (100), NAN without the module. It is the
    /// scale of the sensor, not a share of water in the soil.
    float moisture();

   private:
    JacdacSoilMoistureService _soil;
    JacdacService* _list[1] = {&_soil};
};
