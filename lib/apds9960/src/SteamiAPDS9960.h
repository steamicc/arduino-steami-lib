// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <Wire.h>

#include "SteamiAPDS9960Core.h"

// Arduino class of the APDS-9960: see SteamiAPDS9960Core.h for the methods.
class SteamiAPDS9960 : public SteamiAPDS9960Core {
   public:
    SteamiAPDS9960(TwoWire& wire = Wire, uint8_t address = APDS9960_DEFAULT_ADDRESS)
        : SteamiAPDS9960Core(wire, address) {}
};
