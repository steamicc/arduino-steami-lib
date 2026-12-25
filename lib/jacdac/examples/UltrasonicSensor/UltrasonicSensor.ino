// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Ultrasonic Sensor: print the distance of the object in front, twice a second.
//
// Plug the Ultrasonic Sensor of the KittenBot kit B into the Jacdac connector of the STeaMi board,
// then open the serial monitor at 115200 baud. Without the module the distance is nan. On the
// STeaMi, this sensor goes silent after a moment for now, and the distance stays nan:
// https://github.com/steamicc/micropython-steami-lib/issues/866

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacUltrasonicSensor sensor;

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
