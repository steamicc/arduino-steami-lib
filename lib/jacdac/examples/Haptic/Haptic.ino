// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Haptic Output: vibrates stronger and stronger, once.
//
// Plug the module of the KittenBot Jacdac kit B into the Jacdac connector of the STeaMi board.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacHaptic haptic;

void setup() {
    Serial.begin(115200);  // a missing module is reported there (J01)
    for (int percent = 40; percent <= 100; percent += 20) {
        Serial.print("Vibration: ");
        Serial.print(percent);
        Serial.println(" %");
        haptic.vibrate(400, percent);
        delay(1000);
    }
}

void loop() {}
