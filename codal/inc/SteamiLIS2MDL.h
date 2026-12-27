// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <math.h>

#include "SteamiLIS2MDLCore.h"
#include "SteamiSampler.h"

// CODAL class of the LIS2MDL: the methods of SteamiLIS2MDLCore.h, the same as on Arduino, plus
// events. Call them from a fiber, after steami.init().
//
// With startEvents(), one fiber measures at each period, then sends the event DEVICE_ID_COMPASS of
// value STEAMI_EVT_DATA_UPDATE. Its listeners read last(). Do not call the methods that use the
// chip meanwhile: they would share it with the measure in progress. headingFromVectors() and
// headingFromVectorsTilt() only compute: they take last().raw.
//
// The chip measures 10 times a second by default: see setOdr() for a shorter period.
class SteamiLIS2MDL : public SteamiLIS2MDLCore, public SteamiSampler {
   public:
    // The values of magneticField() and magneticFieldUt().
    struct Measure {
        MagneticField raw;
        MagneticFieldUt ut;
    };

    explicit SteamiLIS2MDL(codal::STM32I2C& i2c, uint8_t address = LIS2MDL_I2C_ADDR, int odrHz = 10,
                           bool tempComp = true, bool lowPower = false, bool drdyEnable = false)
        : SteamiLIS2MDLCore(i2c, address, odrHz, tempComp, lowPower, drdyEnable),
          SteamiSampler(address) {}

    // The last measure of startEvents(), without any bus traffic. Before the first one, `raw` is 0
    // and `ut` is NAN. A measure that failed changes nothing and sends no event.
    const Measure& last() const { return _last; }

   private:
    void measure() override;

    Measure _last = {{0, 0, 0}, {NAN, NAN, NAN}};
};
