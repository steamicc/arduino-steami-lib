// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <math.h>

#include "SteamiSampler.h"
#include "SteamiWsenHidsCore.h"

// CODAL class of the WSEN-HIDS: the methods of SteamiWsenHidsCore.h, the same as on Arduino, plus
// events. Call them from a fiber, after steami.init().
//
// With startEvents(), one fiber measures at each period, then sends two events of value
// STEAMI_EVT_DATA_UPDATE: DEVICE_ID_THERMOMETER and DEVICE_ID_HUMIDITY. Their listeners read
// last(). Do not call the other methods meanwhile: they would share the chip with the measure in
// progress.
class SteamiWsenHids : public SteamiWsenHidsCore, public SteamiSampler {
   public:
    explicit SteamiWsenHids(codal::STM32I2C& i2c, uint8_t address = WSEN_HIDS_DEFAULT_ADDRESS)
        : SteamiWsenHidsCore(i2c, address), SteamiSampler(address) {}

    // The last measure of startEvents(), without any bus traffic. NAN before the first one. A
    // measure that failed changes nothing and sends no event.
    const ReadResult& last() const { return _last; }

   private:
    void measure() override;

    ReadResult _last = {NAN, NAN};
};
