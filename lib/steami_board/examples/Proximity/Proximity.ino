// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - print the proximity measured by the VL53L1X five times per
// second (115200 baud), and say when something is near. Bring a hand slowly
// over the sensor.
//
// Works on every release (V1a, V1b and V1c). read() gives 255 minus the
// distance in millimetres: higher when closer, 0 at 255 mm and beyond or when
// there is no target. isNear() is true below 100 mm; isNear(50) uses another
// threshold. SteamiDistance gives the distance itself, from the same sensor.
//
// If the sensor does not answer, begin() returns false and error() says why;
// the library also logs one message with its code.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiProximity.h>

SteamiProximity proximity;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Serial is ready as soon as Serial.begin() returns on the STeaMi.
    }

    if (proximity.begin()) {
        Serial.print("Proximity sensor: ");
        Serial.println(proximity.chip());
    } else {
        Serial.print("No proximity sensor: ");
        Serial.println(proximity.error());
    }
}

void loop() {
    Serial.print("proximity ");
    Serial.print(proximity.read());
    if (proximity.isNear()) {
        Serial.print(" near");
    }
    Serial.println();
    delay(200);
}
