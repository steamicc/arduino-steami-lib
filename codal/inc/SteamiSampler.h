// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Event.h>
#include <stdint.h>

// What the CODAL classes of the sensors share: one fiber that measures at each period.
//
// An object that sends events is global or static: a measure may still run when a function returns.
class SteamiSampler {
   public:
    SteamiSampler(const SteamiSampler&) = delete;
    SteamiSampler& operator=(const SteamiSampler&) = delete;

    // Measures every `periodMs`, after begin(). Called again, it changes the period. Gives
    // DEVICE_OK or a CODAL error, and then nothing is started.
    int startEvents(uint32_t periodMs = 1000);
    void stopEvents();

   protected:
    // `address` is the one of the chip, on 7 bits: it tells the ticks of two sensors apart.
    explicit SteamiSampler(uint8_t address) : _tick(address) {}
    ~SteamiSampler();

    // Reads the chip, keeps the values and sends the events. Reading sleeps: when started() is
    // false afterwards, stopEvents() came meanwhile and the values are dropped.
    virtual void measure() = 0;
    bool started() const { return _started; }

   private:
    void onTick(codal::Event);

    uint8_t _tick;
    bool _listening = false;
    bool _started = false;
};
