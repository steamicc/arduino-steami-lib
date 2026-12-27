// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <math.h>

#include "SteamiSampler.h"
#include "SteamiWsenPadsCore.h"

// CODAL class of the WSEN-PADS: the methods of SteamiWsenPadsCore.h, the same as on Arduino, plus
// events. Call them from a fiber, after steami.init().
//
// With startEvents(), one fiber measures at each period, then sends the event DEVICE_ID_PRESSURE
// of value STEAMI_EVT_DATA_UPDATE. Its listeners read last(). Do not call the other methods
// meanwhile: they would share the chip with the measure in progress.
//
// last() has the temperature of this chip too, but no event tells it: on a V1a/V1b,
// DEVICE_ID_THERMOMETER is the WSEN-HIDS, as in SteamiBoard.
class SteamiWsenPads : public SteamiWsenPadsCore, public SteamiSampler {
   public:
    explicit SteamiWsenPads(codal::STM32I2C& i2c, uint8_t address = WSEN_PADS_I2C_DEFAULT_ADDR)
        : SteamiWsenPadsCore(i2c, address), SteamiSampler(address) {}

    // The last measure of startEvents(), without any bus traffic. NAN before the first one. A
    // measure that failed changes nothing and sends no event.
    const ReadResult& last() const { return _last; }

   private:
    void measure() override;

    ReadResult _last = {NAN, NAN};
};
