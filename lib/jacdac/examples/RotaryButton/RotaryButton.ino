// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Rotary Button: print its position (20 clicks per turn) and its presses.
//
// Plug the Rotary Button of the KittenBot Jacdac kit A into the Jacdac connector of the STeaMi
// board, then open the serial monitor at 115200 baud.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacRotaryButton knob;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor.
    }
}

void loop() {
    Serial.print("Position: ");
    Serial.print(knob.position(), 0);
    Serial.print(" clicks, presses: ");
    Serial.println(knob.getPresses());
    delay(500);
}
