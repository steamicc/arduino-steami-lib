// SPDX-License-Identifier: GPL-3.0-or-later
//
// Two Jacdac Keycap Buttons: the student shows which one is left and which one is right.
//
// Plug two Keycap Buttons into the Jacdac connector of the STeaMi board (through the hub of the
// kit), then open the serial monitor at 115200 baud and follow the messages.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacKeycapButton left;
JacdacKeycapButton right;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor.
    }
    left.choose("Press the left button");
    right.choose("Press the right button");
}

void loop() {
    if (left.wasPressed()) {
        Serial.println("left");
    }
    if (right.wasPressed()) {
        Serial.println("right");
    }
    delay(20);
}
