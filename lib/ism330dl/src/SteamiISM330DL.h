// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <Wire.h>

#include "SteamiISM330DLCore.h"

// Arduino class of the ISM330DL: see SteamiISM330DLCore.h for the methods.
class SteamiISM330DL : public SteamiISM330DLCore {
   public:
    explicit SteamiISM330DL(TwoWire& wire = Wire, uint8_t address = ISM330DL_DEFAULT_ADDRESS)
        : SteamiISM330DLCore(wire, address) {}
};
