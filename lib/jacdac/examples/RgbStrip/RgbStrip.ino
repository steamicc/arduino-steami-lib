// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac RGB Strip: runs a blue dot along the LED strip, then clears it. Set LENGTH to the number
// of LEDs of the strip.
//
// Plug the module and the Power module of the KittenBot Jacdac kit B into the Jacdac connector of
// the STeaMi board, with a charger on the Power module: a strip needs more current than the board
// gives.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

constexpr int LENGTH = 10;

JacdacRgbStrip strip(0, LENGTH);

void setup() {
    Serial.begin(115200);  // a missing module is reported there (J01)
    for (int i = 0; i < LENGTH; i++) {
        strip.setPixel(i, 0, 0, 255);
        strip.setPixel(i - 1, 0, 0, 0);
        strip.show();
        delay(100);
    }
    strip.clear();
}

void loop() {}
