// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <Wire.h>

#include "SteamiMCP23009ECore.h"

// Arduino class of the MCP23009E: see SteamiMCP23009ECore.h for the methods.
class SteamiMCP23009E : public SteamiMCP23009ECore {
   public:
    SteamiMCP23009E(TwoWire& wire, uint8_t resetPin, uint8_t address = MCP23009_I2C_ADDR,
                    int interruptPin = -1)
        : SteamiMCP23009ECore(wire, resetPin, address, interruptPin >= 0),
          _interruptPin(interruptPin),
          _resetPin(resetPin) {}

    bool begin();

   private:
    int _interruptPin;
    uint8_t _resetPin;
};
