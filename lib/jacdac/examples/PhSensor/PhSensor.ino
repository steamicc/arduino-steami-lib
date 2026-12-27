// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac pH Sensor: print the pH of a liquid every second.
//
// Plug the pH Sensor of Forward Education into the Jacdac connector of the STeaMi board, then open
// the serial monitor at 115200 baud. Without the module the pH is nan. 7 is neutral, less is
// acidic, more is basic. Only the probe goes into the liquid: keep the electronics dry.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacPhSensor sensor;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor.
    }
}

void loop() {
    Serial.print("pH: ");
    Serial.println(sensor.ph());
    delay(1000);
}
