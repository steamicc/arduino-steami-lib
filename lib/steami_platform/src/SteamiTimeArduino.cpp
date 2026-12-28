// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiTarget.h"
#include "SteamiTime.h"

#ifndef STEAMI_TARGET_CODAL

#include <Arduino.h>

uint32_t steamiMillis() {
    return millis();
}

void steamiSleepMs(uint32_t ms) {
    delay(ms);
}

void steamiWaitUs(uint32_t us) {
    delayMicroseconds(us);
}

#endif
