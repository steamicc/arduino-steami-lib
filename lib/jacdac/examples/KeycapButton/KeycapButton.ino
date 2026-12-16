// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Keycap Button: count the presses, even those made during the delay().
//
// Plug the Keycap Button of the KittenBot Jacdac kit A into the Jacdac connector of the STeaMi
// board, then open the serial monitor at 115200 baud.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacKeycapButton button;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor.
    }
}

void loop() {
    Serial.print("Presses this second: ");
    Serial.println(button.getPresses());
    delay(1000);
}
