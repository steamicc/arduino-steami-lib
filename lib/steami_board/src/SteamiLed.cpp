// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiLed.h"

#include <Arduino.h>

namespace {

// The pins of the variant, lit when HIGH.
constexpr uint32_t kPins[3] = {static_cast<uint32_t>(LED_RED), static_cast<uint32_t>(LED_GREEN),
                               static_cast<uint32_t>(LED_BLUE)};

}  // namespace

SteamiLed::SteamiLed() = default;

uint32_t SteamiLed::pin(Color c) {
    if (!_ready) {
        _ready = true;
        // Without a write: an LED that another SteamiLed object lit stays on.
        for (uint32_t p : kPins) {
            pinMode(p, OUTPUT);
        }
    }
    return kPins[c];
}

void SteamiLed::write(Color c, bool lit) {
    if (c >= COUNT) {
        return;
    }
    digitalWrite(pin(c), lit ? HIGH : LOW);
}

void SteamiLed::on(Color c) {
    write(c, true);
}

void SteamiLed::off() {
    write(RED, false);
    write(GREEN, false);
    write(BLUE, false);
}

void SteamiLed::off(Color c) {
    write(c, false);
}

void SteamiLed::toggle(Color c) {
    if (c >= COUNT) {
        return;
    }
    const uint32_t p = pin(c);
    digitalWrite(p, digitalRead(p) == HIGH ? LOW : HIGH);
}
