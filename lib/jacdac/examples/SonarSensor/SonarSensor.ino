// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Sonar Sensor: print the distance of the object in front, twice a second.
//
// Plug the Sonar Sensor of the Climate Action Kit (Forward Education) into the Jacdac connector of
// the STeaMi board, then open the serial monitor at 115200 baud. Without the module the distance
// is nan.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacSonarSensor sensor;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor.
    }
}

void loop() {
    Serial.print("Distance: ");
    Serial.print(sensor.distance());
    Serial.println(" cm");
    delay(500);
}
