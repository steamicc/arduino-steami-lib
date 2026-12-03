// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - print the face or the edge of the board that points down
// each time it changes (115200 baud). Turn the board slowly.
//
// Works on every release (V1a, V1b and V1c): the ISM330DL accelerometer.
// orientation() gives "SCREEN_UP", "SCREEN_DOWN", "TOP_EDGE_DOWN",
// "BOTTOM_EDGE_DOWN", "LEFT_EDGE_DOWN", "RIGHT_EDGE_DOWN", or "MOVING" while
// no axis reads more than 0.75 g (the board is tilted or shaken).

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiAccelerometer.h>
#include <string.h>

SteamiAccelerometer accelerometer;
const char* last = "";

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Serial is ready as soon as Serial.begin() returns on the STeaMi.
    }

    if (!accelerometer.begin()) {
        Serial.print("No accelerometer: ");
        Serial.println(accelerometer.error());
    }
}

void loop() {
    const char* now = accelerometer.orientation();
    if (strcmp(now, last) != 0) {
        Serial.println(now);
        last = now;  // a string literal of the driver: it stays valid
    }
    delay(100);
}
