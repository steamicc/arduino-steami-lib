// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Line Sensor: print what its three spots see, five times a second: # bright, . dark.
//
// Plug the Line Sensor of the Climate Action Kit (Forward Education) into the Jacdac connector of
// the STeaMi board, then open the serial monitor at 115200 baud. Without the module the values
// are nan.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacLineSensor sensor;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor.
    }
}

void loop() {
    for (int spot = 1; spot <= 3; spot++) {
        Serial.print(sensor.isBright(spot) ? '#' : '.');
    }
    const JacdacLineSpots light = sensor.read();
    Serial.print("  ");
    Serial.print(light.spot1);
    Serial.print(" % ");
    Serial.print(light.spot2);
    Serial.print(" % ");
    Serial.print(light.spot3);
    Serial.println(" %");
    delay(200);
}
