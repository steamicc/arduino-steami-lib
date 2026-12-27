// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <math.h>

#include "SteamiBME280Core.h"
#include "SteamiSampler.h"

// CODAL class of the BME280: the methods of SteamiBME280Core.h, the same as on Arduino, plus
// events. Call them from a fiber, after steami.init().
//
// With startEvents(), one fiber measures at each period, then sends three events of value
// STEAMI_EVT_DATA_UPDATE: DEVICE_ID_THERMOMETER, DEVICE_ID_HUMIDITY and DEVICE_ID_PRESSURE. Their
// listeners read last(). Do not call the other methods meanwhile: they would share the chip with
// the measure in progress.
class SteamiBME280 : public SteamiBME280Core, public SteamiSampler {
   public:
    explicit SteamiBME280(codal::STM32I2C& i2c, uint8_t address = BME280_DEFAULT_ADDRESS)
        : SteamiBME280Core(i2c, address), SteamiSampler(address) {}

    // The last measure of startEvents(), without any bus traffic. NAN before the first one. A
    // measure that failed changes nothing and sends no event.
    const ReadResult& last() const { return _last; }

   private:
    void measure() override;

    ReadResult _last = {NAN, NAN, NAN};
};
