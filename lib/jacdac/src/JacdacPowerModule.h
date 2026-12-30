// SPDX-License-Identifier: GPL-3.0-or-later
// Power module of the KittenBot Jacdac kit B. One Power module is two devices on the bus, one per
// channel: the object looks at all of them. No on() nor off(): a module that feeds the chain
// alone would cut itself too, until its charger is unplugged and plugged in again.
#pragma once

#include "JacdacModule.h"

constexpr uint8_t JACDAC_MAX_POWER_CHANNELS = 4;  // two Power modules

class JacdacPowerService : public JacdacService {
   public:
    JacdacPowerService() : JacdacService(JACDAC_POWER_CLASS) {}
};

class JacdacPowerModule : public JacdacModule {
   public:
    JacdacPowerModule()
        : JacdacModule("Power module", "JacdacPowerModule", _list, 1, nullptr, 0, 0) {}
    ~JacdacPowerModule() override;

    /// "OVERLOAD", "POWERING", "OVERPROVISION" or "DISALLOWED": the first one that a channel
    /// tells, in this order. Empty without the module.
    String status();
    /// True once if a channel was overloaded since the last call.
    bool wasOverloaded();

   protected:
    void tellIgnored() override {}                     // the other devices are the other channels
    bool needsPower() const override { return true; }  // for the J01 line about its charger

   private:
    struct Channel {
        uint8_t id[JACDAC_ID_SIZE];
        uint8_t index;
        bool used;
    };

    static void onEvent(void* ctx, uint8_t code, const uint8_t* payload, uint8_t len);
    /// Listens to the channels on the bus. False without the module.
    bool listen();

    JacdacPowerService _power;
    JacdacService* _list[1] = {&_power};
    Channel _channels[JACDAC_MAX_POWER_CHANNELS] = {};
    volatile bool _overloaded = false;
};
