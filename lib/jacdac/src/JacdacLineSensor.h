// SPDX-License-Identifier: GPL-3.0-or-later
// Line Sensor of the Climate Action Kit (Forward Education). Three spots that tell a bright
// surface from a dark one, one Jacdac service each.
#pragma once

#include <math.h>

#include "JacdacSensorModule.h"

class JacdacReflectedLightService : public JacdacSensorService {
   public:
    JacdacReflectedLightService() : JacdacSensorService(0x126C4CB2) {}
    /// Light sent back in percent, from dark (0) to bright (100), NAN without an answer.
    float brightness();
};

/// Light sent back to each spot in percent, from dark (0) to bright (100).
struct JacdacLineSpots {
    float spot1;
    float spot2;
    float spot3;
};

class JacdacLineSensor : public JacdacSensorModule {
   public:
    explicit JacdacLineSensor(int number = 0)
        : JacdacSensorModule("Line sensor", "JacdacLineSensor", _list, SPOTS, number) {}

    /// The three spots, in the order of the module; NAN without the module.
    JacdacLineSpots read();
    /// True if the surface under this spot (1, 2 or 3) sends back 50 % of the light or more.
    bool isBright(int spot);

   protected:
    bool configure() override;

   private:
    static constexpr uint8_t SPOTS = 3;

    float brightness(uint8_t i) { return i < _found ? _spots[i].brightness() : NAN; }

    JacdacReflectedLightService _spots[SPOTS];
    JacdacService* _list[SPOTS] = {&_spots[0], &_spots[1], &_spots[2]};
    uint8_t _found = 0;  // spots the module has
};
