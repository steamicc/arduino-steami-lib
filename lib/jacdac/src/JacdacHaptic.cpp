// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacHaptic.h"

#include <math.h>

namespace {
constexpr uint16_t CMD_VIBRATE = 0x80;
constexpr float UNIT_MS = 8;
constexpr long STEP_UNITS = 255;  // the longest step
constexpr uint8_t MAX_STEPS =
    static_cast<uint8_t>(JACDAC_VIBRATION_MAX_MS / UNIT_MS / STEP_UNITS) + 1;
}  // namespace

void JacdacVibrationMotorService::vibrate(float ms, uint8_t intensity) {
    uint8_t payload[2 * MAX_STEPS];
    uint8_t len = 0;
    if (ms > 0 && intensity > 0) {
        long units =
            lroundf((ms < JACDAC_VIBRATION_MAX_MS ? ms : JACDAC_VIBRATION_MAX_MS) / UNIT_MS);
        if (units < 1) {
            units = 1;
        }
        while (units > 0 && len < sizeof(payload)) {
            payload[len++] = static_cast<uint8_t>(units < STEP_UNITS ? units : STEP_UNITS);
            payload[len++] = intensity;
            units -= STEP_UNITS;
        }
    }
    command(CMD_VIBRATE, payload, len);
}

void JacdacHaptic::vibrate(float ms, float percent) {
    if (!jacdacAllFinite({ms, percent}) || !bind()) {
        return;
    }
    const float clamped = percent < 0 ? 0 : (percent > 100 ? 100 : percent);
    _motor.vibrate(ms, static_cast<uint8_t>(lroundf(clamped * 255 / 100)));
}
