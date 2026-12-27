// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <Wire.h>

#include "SteamiBME280Core.h"

// Arduino class of the BME280: see SteamiBME280Core.h for the methods.
//
// The class and header carry a "Steami" prefix because the popular "BME280"
// Library Manager library ships its own BME280.h and class BME280: with both
// installed, #include <BME280.h> would resolve to that library.
class SteamiBME280 : public SteamiBME280Core {
   public:
    SteamiBME280(TwoWire& wire = Wire, uint8_t address = BME280_DEFAULT_ADDRESS)
        : SteamiBME280Core(wire, address) {}
};
