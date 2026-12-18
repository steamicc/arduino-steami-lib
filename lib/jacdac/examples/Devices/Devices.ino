// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac: list the modules plugged into the Jacdac connector of the STeaMi board, every two
// seconds, with their device id and their name.
//
// Open the serial monitor at 115200 baud, then plug and unplug modules.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor.
    }
}

void loop() {
    Serial.println("Modules on the Jacdac bus:");
    if (Jacdac.printDevices(Serial) == 0) {
        Serial.println("(none)");
    }
    delay(2000);
}
