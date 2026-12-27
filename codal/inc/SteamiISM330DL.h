// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <math.h>

#include "SteamiISM330DLCore.h"
#include "SteamiSampler.h"

// CODAL class of the ISM330DL: the methods of SteamiISM330DLCore.h, the same as on Arduino, plus
// events. Call them from a fiber, after steami.init().
//
// With startEvents(), one fiber measures at each period, then sends two events of value
// STEAMI_EVT_DATA_UPDATE: DEVICE_ID_ACCELEROMETER and DEVICE_ID_GYROSCOPE. Their listeners read
// last(). Do not call the other methods meanwhile: they would share the chip with the measure in
// progress.
class SteamiISM330DL : public SteamiISM330DLCore, public SteamiSampler {
   public:
    // The values of accelerationG() and gyroscopeDps().
    struct Measure {
        Vector3 accelerationG;
        Vector3 gyroscopeDps;
    };

    explicit SteamiISM330DL(codal::STM32I2C& i2c, uint8_t address = ISM330DL_DEFAULT_ADDRESS)
        : SteamiISM330DLCore(i2c, address), SteamiSampler(address) {}

    // The last measure of startEvents(), without any bus traffic. NAN before the first one. A
    // measure that failed changes nothing and sends no event.
    const Measure& last() const { return _last; }

   private:
    void measure() override;

    Measure _last = {{NAN, NAN, NAN}, {NAN, NAN, NAN}};
};
