// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac RGB Ring: red, green, then blue, one second each, then one pixel after the other in
// yellow, then off.
//
// Plug the RGB Ring of the KittenBot Jacdac kit A into the Jacdac connector of the STeaMi board.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacRgbRing ring;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor.
    }
    Serial.print("Pixels: ");
    Serial.println(ring.numPixels());

    ring.fill(255, 0, 0);
    delay(1000);
    ring.fill(0, 255, 0);
    delay(1000);
    ring.fill(0, 0, 255);
    delay(1000);
    for (int i = 0; i < ring.numPixels(); i++) {  // one pixel after the other
        ring.setPixel(i, 255, 255, 0);
        ring.show();
        delay(100);
    }
    ring.clear();
}

void loop() {}
