// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiAPDS9960Core.h"
#include "SteamiSampler.h"

// CODAL class of the APDS-9960: the methods of SteamiAPDS9960Core.h, the same as on Arduino, plus
// events. Call them from a fiber, after steami.init().
//
// With startEvents(), one fiber measures at each period what is enabled:
// - enableLightSensor(), or nothing enabled: DEVICE_ID_LIGHT_SENSOR, value STEAMI_EVT_DATA_UPDATE;
// - enableProximitySensor(): STEAMI_ID_PROXIMITY, value STEAMI_EVT_DATA_UPDATE;
// - enableGestureSensor(): STEAMI_ID_HAND_GESTURE when a gesture ends, and the value of the event
//   is the Gesture. Its engine takes the proximity for itself: no event for it then.
//
// The listeners read last(). Do not call the other methods meanwhile: they would share the chip
// with the measure in progress.
class SteamiAPDS9960 : public SteamiAPDS9960Core, public SteamiSampler {
   public:
    struct Measure {
        uint16_t ambient;
        uint16_t red;
        uint16_t green;
        uint16_t blue;
        uint8_t proximity;
        Gesture gesture;
    };

    explicit SteamiAPDS9960(codal::STM32I2C& i2c, uint8_t address = APDS9960_DEFAULT_ADDRESS)
        : SteamiAPDS9960Core(i2c, address), SteamiSampler(address) {}

    // The last measures of startEvents(), without any bus traffic. 0 and NONE before the first
    // ones. A measure that failed changes nothing and sends no event.
    const Measure& last() const { return _last; }

   private:
    void measure() override;
    void measureLight();
    void measureProximity();
    void measureGesture();

    Measure _last = {0, 0, 0, 0, 0, Gesture::NONE};
};
