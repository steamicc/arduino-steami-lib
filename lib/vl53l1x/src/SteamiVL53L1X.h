// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <Wire.h>

#include "SteamiVL53L1XCore.h"

// Arduino class of the VL53L1X: see SteamiVL53L1XCore.h for the methods.
class SteamiVL53L1X : public SteamiVL53L1XCore {
   public:
    SteamiVL53L1X(TwoWire& wire = Wire, uint8_t address = VL53L1X_I2C_DEFAULT_ADDR)
        : SteamiVL53L1XCore(wire, address) {}
};
