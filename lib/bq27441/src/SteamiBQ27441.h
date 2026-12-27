// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <Wire.h>

#include "SteamiBQ27441Core.h"

// Arduino class of the BQ27441: see SteamiBQ27441Core.h for the methods. With the pin wired to
// GPOUT, begin() and powerOn() also wake a gauge left in shutdown by powerOff().
class SteamiBQ27441 : public SteamiBQ27441Core {
   public:
    SteamiBQ27441(TwoWire& wire = Wire, uint16_t capacity_mAh = LIPO_BATTERY_CAPACITY,
                  uint8_t address = BQ27441_I2C_ADDRESS, int gpout_pin = -1)
        : SteamiBQ27441Core(wire, capacity_mAh, address), _gpout_pin(gpout_pin) {}

    bool begin();
    void powerOn();
    void powerOff();

   private:
    void releaseGpout();
    void pulseWakeUp();

    int _gpout_pin;
};
