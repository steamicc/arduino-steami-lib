// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiBoard.h"
#include "SteamiHandle.h"
#include "SteamiTypes.h"

/// Proximity (infrared reflection) from the APDS-9960, shared with SteamiLight, SteamiColor and
/// SteamiGesture. V1a and V1b only: a V1c reports E20.
///
/// begin() turns the proximity engine on and leaves the light, colour and gesture engines as they
/// are. While SteamiGesture tracks a hand, the chip serves the gesture first and the proximity
/// reading pauses.
class SteamiProximity {
   public:
    /// Stores the address of the board only; touches no hardware.
    explicit SteamiProximity(SteamiBoard& board = Steami);

    /// False, with one message, when the proximity sensor is absent or not on this board.
    /// Idempotent. On the first success it enables the proximity engine.
    bool begin();
    bool isAvailable() const { return _handle.isAvailable(); }
    SteamiStatus status() const { return _handle.status(); }
    const char* error() const { return _handle.error(); }
    const char* chip() const { return _handle.chip(); }

    /// Raw proximity count, 0 to 255, higher when an object comes closer (not a distance);
    /// 0 when unavailable.
    uint8_t read();

   private:
    SteamiHandle _handle;
};
