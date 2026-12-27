// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiSampler.h"
#include "SteamiVL53L1XCore.h"

// CODAL class of the VL53L1X: the methods of SteamiVL53L1XCore.h, the same as on Arduino, plus
// events. Call them from a fiber, after steami.init().
//
// With startEvents(), one fiber measures at each period, then sends DEVICE_ID_DISTANCE, value
// STEAMI_EVT_DATA_UPDATE: the listeners read last(). Do not call the other methods meanwhile: they
// would share the chip with the measure in progress.
//
// The chip measures ahead: a distance can be as old as the previous event. For a moving object,
// take a short period, or call setFast() before startEvents().
class SteamiVL53L1X : public SteamiVL53L1XCore, public SteamiSampler {
   public:
    struct Measure {
        uint16_t distanceMm;  // 0 when rangeStatus is not RANGE_STATUS_VALID
        uint8_t rangeStatus;  // see rangeStatus()
    };

    explicit SteamiVL53L1X(codal::STM32I2C& i2c, uint8_t address = VL53L1X_I2C_DEFAULT_ADDR)
        : SteamiVL53L1XCore(i2c, address), SteamiSampler(address) {}

    // The last measure of startEvents(), without any bus traffic. RANGE_STATUS_UNKNOWN before the
    // first one. "No target" is a measure too, and sends its event. A transfer that failed or a
    // timeout changes nothing and sends no event.
    const Measure& last() const { return _last; }

   private:
    void measure() override;

    Measure _last = {0, RANGE_STATUS_UNKNOWN};
};
