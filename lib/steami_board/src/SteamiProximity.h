// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiBoard.h"
#include "SteamiHandle.h"
#include "SteamiTypes.h"

/// Proximity from the VL53L1X time-of-flight sensor, on every release (V1a, V1b and V1c). It
/// shares the driver of the board with SteamiDistance and reads it in the same way.
class SteamiProximity {
   public:
    /// Stores the address of the board only; touches no hardware.
    explicit SteamiProximity(SteamiBoard& board = Steami);

    /// False, with one message, when the chip does not answer. Idempotent.
    bool begin() { return _handle.begin(); }
    bool isAvailable() const { return _handle.isAvailable(); }
    SteamiStatus status() const { return _handle.status(); }
    const char* error() const { return _handle.error(); }
    const char* chip() const { return _handle.chip(); }

    /// 255 minus the distance in mm: higher when closer, 0 at 255 mm and beyond. 0 when there is no
    /// valid target or when the sensor is unavailable; like SteamiDistance, a 0 mm result counts as
    /// no result, so the highest value read in practice is 254 (1 mm).
    uint8_t read();

    /// True when a valid target is closer than thresholdMm millimetres.
    bool isNear(uint16_t thresholdMm = 100);

   private:
    SteamiHandle _handle;
};
