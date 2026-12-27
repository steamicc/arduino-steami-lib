// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Event.h>
#include <math.h>

#include "SteamiBME280Core.h"

// CODAL class of the BME280: the methods of SteamiBME280Core.h, the same as on Arduino, plus
// events. Call them from a fiber, after steami.init().
//
// With startEvents(), one fiber measures at each period, then sends three events of value
// STEAMI_EVT_DATA_UPDATE: DEVICE_ID_THERMOMETER, DEVICE_ID_HUMIDITY and DEVICE_ID_PRESSURE. Their
// listeners read last(). Do not call the other methods meanwhile: they would share the chip with
// the measure in progress.
//
// An object that sends events is global or static: a measure may still run when a function returns.
class SteamiBME280 : public SteamiBME280Core {
   public:
    explicit SteamiBME280(codal::STM32I2C& i2c, uint8_t address = BME280_DEFAULT_ADDRESS)
        : SteamiBME280Core(i2c, address), _tick(address) {}
    ~SteamiBME280();

    SteamiBME280(const SteamiBME280&) = delete;
    SteamiBME280& operator=(const SteamiBME280&) = delete;

    // Measures every `periodMs`, after begin(). Called again, it changes the period. Gives
    // DEVICE_OK or a CODAL error, and then nothing is started.
    int startEvents(uint32_t periodMs = 1000);
    void stopEvents();

    // The last measure of startEvents(), without any bus traffic. NAN before the first one. A
    // measure that failed changes nothing and sends no event.
    const ReadResult& last() const { return _last; }

   private:
    void measure(codal::Event);

    ReadResult _last = {NAN, NAN, NAN};
    uint8_t _tick;
    bool _listening = false;
    bool _started = false;
};
