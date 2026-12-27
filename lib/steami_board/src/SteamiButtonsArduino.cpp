// SPDX-License-Identifier: GPL-3.0-or-later

// The pins of A, B and MENU on Arduino.

#include <Arduino.h>

#include "SteamiButtons.h"

void SteamiButtons::attachPins() {
    void (*const handlers[MCU_COUNT])() = {edgeA, edgeB, edgeMenu};
    for (uint8_t i = 0; i < MCU_COUNT; i++) {
        pinMode(_mcuPins[i], INPUT_PULLUP);
        // CHANGE: the debounce runs on both edges. attachInterrupt() keeps the pull-up.
        attachInterrupt(digitalPinToInterrupt(_mcuPins[i]), handlers[i], CHANGE);
    }
}

bool SteamiButtons::isDown(uint8_t i) const {
    return digitalRead(_mcuPins[i]) == LOW;
}
