// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiBoard.h"
#include "SteamiHandle.h"
#include "SteamiTypes.h"

/// Distance in mm or cm from the VL53L1X time-of-flight sensor.
class SteamiDistance {
   public:
    /// Stores the address of the board only; touches no hardware.
    explicit SteamiDistance(SteamiBoard& board = Steami);

    /// False, with one message, when the chip does not answer. Idempotent.
    bool begin() { return _handle.begin(); }
    bool isAvailable() const { return _handle.isAvailable(); }
    SteamiStatus status() const { return _handle.status(); }
    const char* error() const { return _handle.error(); }
    const char* chip() const { return _handle.chip(); }

    /// Distance in mm; -1 when unavailable or when the sensor gives no result.
    int read();

    /// Distance in cm; NAN when read() is -1.
    float cm();

    /// Measures about 26 times per second, up to about 1.3 m, for a moving object. True when done.
    /// read() and cm() then wait for the next measure, about 40 ms: a loop needs no delay(), and
    /// calls only one of them per turn. Lasts until the program ends, for SteamiProximity too.
    /// Calls begin() on first use.
    bool setFast();

   private:
    SteamiHandle _handle;
};

/// Distance in mm read through a handle routed to the VL53L1X (begins it on first use); -1 when
/// unavailable or when the sensor gives no result. Shared by SteamiDistance and SteamiProximity,
/// so both read the one driver of the board in the same way.
int steamiReadDistanceMm(SteamiHandle& handle);
