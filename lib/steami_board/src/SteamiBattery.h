// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

#include "SteamiBoard.h"
#include "SteamiHandle.h"
#include "SteamiTypes.h"

/// Battery state from the BQ27441 fuel gauge.
class SteamiBattery {
   public:
    /// Stores the address of the board only; touches no hardware.
    explicit SteamiBattery(SteamiBoard& board = Steami);

    /// False, with one message, when the chip does not answer. Idempotent.
    bool begin() { return _handle.begin(); }
    bool isAvailable() const { return _handle.isAvailable(); }
    SteamiStatus status() const { return _handle.status(); }
    const char* error() const { return _handle.error(); }
    const char* chip() const { return _handle.chip(); }

    /// State of charge in %; 0 when unavailable.
    uint8_t percent();

    /// Battery voltage in V; NAN when unavailable or when the gauge reads 0 mV.
    float voltage();

    /// Average current in mA, positive while charging; 0 when unavailable.
    int16_t current();

    /// True while the battery is charging (current() > 0).
    bool isCharging();

    /// Remaining capacity in mAh; 0 when unavailable.
    uint16_t capacity();

    /// Capacity in mAh when fully charged, as learnt by the gauge; 0 when unavailable.
    uint16_t fullCapacity();

    /// State of health in %: fullCapacity() against the design capacity, as estimated by the
    /// gauge; 0 when unavailable.
    uint8_t health();

    /// Temperature of the battery in degrees Celsius, as measured by the gauge; NAN when
    /// unavailable or when the gauge reads 0 K.
    float temperature();

    /// Minutes left before the battery is empty at the present average current:
    /// capacity() / |current()| x 60, up to 32767. -1 when the battery is not discharging
    /// (current() >= 0: charging, full or no battery) or when unavailable.
    int16_t minutesLeft();

   private:
    SteamiHandle _handle;
};
