// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - beep and print a message each time the board falls freely
// (115200 baud). Drop it from a few centimetres onto a soft cushion.
//
// Works on every release (V1a, V1b and V1c): the ISM330DL accelerometer.
// At rest the accelerometer reads 1 g (the gravity); while the board falls it
// reads close to 0 g. isFalling() is true below 0.3 g, or below the threshold
// given in g. The loop samples every 5 ms: a fall from 10 cm lasts about
// 140 ms.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiAccelerometer.h>

SteamiAccelerometer accelerometer;
bool falling = false;
int falls = 0;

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
    const bool now = accelerometer.isFalling();
    if (now && !falling) {
        falls++;
        tone(SPEAKER, 1760, 150);
        Serial.print("Fall ");
        Serial.println(falls);
    }
    falling = now;
    delay(5);
}
