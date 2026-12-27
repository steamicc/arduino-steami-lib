// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiBQ27441Core.h"

// CODAL class of the BQ27441: the methods of SteamiBQ27441Core.h, the same as on Arduino. Call them
// from a fiber, after steami.init(). No events: a program reads the battery when it needs it.
//
// begin() and the setters put the gauge in its configuration mode and wait for it: the other fibers
// run meanwhile, but none of them may call the gauge.
class SteamiBQ27441 : public SteamiBQ27441Core {
   public:
    explicit SteamiBQ27441(codal::STM32I2C& i2c, uint16_t capacity_mAh = LIPO_BATTERY_CAPACITY,
                           uint8_t address = BQ27441_I2C_ADDRESS)
        : SteamiBQ27441Core(i2c, capacity_mAh, address) {}

    bool begin() { return beginChip(); }
    // The GPOUT pin is not used: nothing here ends a powerOff().
    void powerOn() { powerOnChip(); }
    void powerOff() { powerOffChip(); }
};
