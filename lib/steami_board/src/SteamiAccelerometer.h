// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiBoard.h"
#include "SteamiHandle.h"
#include "SteamiTypes.h"

/// Acceleration in g (screen up and flat reads z of about -1): ISM330DL on every release.
class SteamiAccelerometer {
   public:
    /// Stores the address of the board only; touches no hardware.
    explicit SteamiAccelerometer(SteamiBoard& board = Steami);

    /// False, with one message, when the accelerometer does not answer. Idempotent. On success
    /// it sets the +-8 g range at 104 Hz on the shared ISM330DL, so isShaken() can see more than
    /// 2 g: code that uses `Steami.ism330dl()` sees that range too.
    bool begin();
    bool isAvailable() const { return _handle.isAvailable(); }
    SteamiStatus status() const { return _handle.status(); }
    const char* error() const { return _handle.error(); }
    const char* chip() const { return _handle.chip(); }

    /// Acceleration in g, calibration offset included; NAN on every axis when unavailable.
    SteamiVector read();
    float x() { return read().x; }
    float y() { return read().y; }
    float z() { return read().z; }

    /// Norm of read() in g, NAN when unavailable.
    float strength();

    /// True when strength() is above `g`.
    bool isShaken(float g = 2.0f) { return strength() > g; }

    /// True while the board falls freely: strength() below `thresholdG` (about 0 g in free fall,
    /// 1 g at rest). Computed from one reading, like isShaken(); false when unavailable.
    bool isFalling(float thresholdG = 0.3f) { return strength() < thresholdG; }

    /// The face or edge that points down, from SteamiISM330DL::orientation(): "SCREEN_UP",
    /// "SCREEN_DOWN", "TOP_EDGE_DOWN", "BOTTOM_EDGE_DOWN", "LEFT_EDGE_DOWN", "RIGHT_EDGE_DOWN", or
    /// "MOVING" when no axis reads more than 0.75 g. "" when unavailable or when the read fails.
    const char* orientation();

   private:
    SteamiHandle _handle;
};
