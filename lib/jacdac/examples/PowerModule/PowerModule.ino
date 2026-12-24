// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Power module: prints its status every second, and the overloads.
//
// Plug the Power module of the KittenBot Jacdac kit B into the Jacdac connector of the STeaMi
// board, and its charger.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacPowerModule power;

void setup() {
    Serial.begin(115200);  // a missing module is reported there (J01)
}

void loop() {
    Serial.print("Power module: ");
    Serial.println(power.status());
    if (power.wasOverloaded()) {
        Serial.println("Overload: unplug a servo or a strip");
    }
    delay(1000);
}
