// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Solar Sensor: print the light level twice a second.
//
// Plug the Solar Sensor of the Climate Action Kit (Forward Education) into the Jacdac connector of
// the STeaMi board, then open the serial monitor at 115200 baud. Without the module the level
// is nan.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacSolarSensor sensor;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor.
    }
}

void loop() {
    Serial.print("Light: ");
    Serial.print(sensor.lightLevel());
    Serial.println(" %");
    delay(500);
}
