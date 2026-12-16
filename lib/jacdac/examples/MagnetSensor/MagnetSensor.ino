// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Magnet Sensor: say when a magnet comes near, and print its strength.
//
// Plug the Magnet Sensor of the KittenBot Jacdac kit A into the Jacdac connector of the STeaMi
// board, then open the serial monitor at 115200 baud.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacMagnetSensor sensor;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor.
    }
}

void loop() {
    if (sensor.wasDetected()) {
        Serial.println("Magnet!");
    }
    Serial.print("Strength: ");
    Serial.print(sensor.strength());
    Serial.println(" %");
    delay(500);
}
