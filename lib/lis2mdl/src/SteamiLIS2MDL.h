// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <Wire.h>

#include "SteamiLIS2MDLCore.h"

// Arduino class of the LIS2MDL: see SteamiLIS2MDLCore.h for the methods.
class SteamiLIS2MDL : public SteamiLIS2MDLCore {
   public:
    SteamiLIS2MDL(TwoWire& wire = Wire, uint8_t address = LIS2MDL_I2C_ADDR, int odrHz = 10,
                  bool tempComp = true, bool lowPower = false, bool drdyEnable = false)
        : SteamiLIS2MDLCore(wire, address, odrHz, tempComp, lowPower, drdyEnable) {}
};
