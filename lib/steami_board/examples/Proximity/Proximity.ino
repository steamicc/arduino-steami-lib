// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - print the proximity measured by the APDS-9960 five times
// per second (115200 baud). Bring a hand slowly over the sensor.
//
// V1a and V1b only. A V1c has no proximity sensor: begin() returns false and
// the library logs one message ending in (E20).
//
// read() is the raw count of the reflected infrared light, from 0 to 255,
// higher when an object comes closer (not a distance: use SteamiDistance for
// millimetres). The reading pauses while a hand is tracked by SteamiGesture.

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
    Serial.println(proximity.read());
    delay(200);
}
