// SPDX-License-Identifier: GPL-3.0-or-later

// The pins of SteamiLed on Arduino.

#include <Arduino.h>

#include "SteamiLed.h"

namespace {

// The pins of the variant, lit when HIGH.
constexpr uint32_t kPins[3] = {static_cast<uint32_t>(LED_RED), static_cast<uint32_t>(LED_GREEN),
                               static_cast<uint32_t>(LED_BLUE)};

}  // namespace

// Without a write: an LED that another SteamiLed object lit stays on.
void SteamiLed::beginPins() {
    for (uint32_t p : kPins) {
        pinMode(p, OUTPUT);
    }
}

void SteamiLed::writePin(Color c, bool lit) {
    digitalWrite(kPins[c], lit ? HIGH : LOW);
}

bool SteamiLed::isLit(Color c) {
    return digitalRead(kPins[c]) == HIGH;
}
