// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <Wire.h>

#include "SteamiWsenHidsCore.h"

// Arduino class of the WSEN-HIDS: see SteamiWsenHidsCore.h for the methods.
class SteamiWsenHids : public SteamiWsenHidsCore {
   public:
    SteamiWsenHids(TwoWire& wire = Wire, uint8_t address = WSEN_HIDS_DEFAULT_ADDRESS)
        : SteamiWsenHidsCore(wire, address) {}
};
