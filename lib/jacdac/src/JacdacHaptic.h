// SPDX-License-Identifier: GPL-3.0-or-later
// Haptic Output (vibration motor) of the KittenBot Jacdac kit B.
#pragma once

#include "JacdacModule.h"

constexpr float JACDAC_VIBRATION_MAX_MS = 10000;

class JacdacVibrationMotorService : public JacdacService {
   public:
    JacdacVibrationMotorService() : JacdacService(0x183FC4A2) {}
    /// Vibrates for `ms` milliseconds; an intensity (0 to 255) or a duration of 0 stops.
    void vibrate(float ms, uint8_t intensity);
};

class JacdacHaptic : public JacdacModule {
   public:
    explicit JacdacHaptic(int number = 0)
        : JacdacModule("Haptic", "JacdacHaptic", _list, 1, nullptr, 0, number) {}

    /// Vibrates for `ms` milliseconds (10 s at most) at `percent` of the full strength. Returns
    /// at once: the module stops by itself. 0 stops it.
    void vibrate(float ms, float percent = 100);

   private:
    JacdacVibrationMotorService _motor;
    JacdacService* _list[1] = {&_motor};
};
