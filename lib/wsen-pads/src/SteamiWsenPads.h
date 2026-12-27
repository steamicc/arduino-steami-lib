// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <Wire.h>

#include "SteamiWsenPadsCore.h"

// Arduino class of the WSEN-PADS: see SteamiWsenPadsCore.h for the methods.
class SteamiWsenPads : public SteamiWsenPadsCore {
   public:
    SteamiWsenPads(TwoWire& wire = Wire, uint8_t address = WSEN_PADS_I2C_DEFAULT_ADDR)
        : SteamiWsenPadsCore(wire, address) {}
};
