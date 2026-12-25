// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Moisture Sensor: print the moisture of the soil every second.
//
// Plug the Moisture Sensor of the Climate Action Kit (Forward Education) into the Jacdac connector
// of the STeaMi board, then open the serial monitor at 115200 baud. Without the module the moisture
// is nan. Only the probe goes into the soil: keep the electronics dry.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacMoistureSensor sensor;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor.
    }
}

void loop() {
    Serial.print("Moisture: ");
    Serial.print(sensor.moisture());
    Serial.println(" %");
    delay(1000);
}
