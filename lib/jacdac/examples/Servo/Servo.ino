// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Servo module: turns the servo plugged on output 1 back and forth, three times.
//
// Plug the module and the Power module of the KittenBot Jacdac kit B into the Jacdac connector of
// the STeaMi board, with a charger on the Power module: a servo needs more current than the board
// gives.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacServo servo(0, 1);  // first Servo module, output 1

const int ANGLES[] = {0, 90, 180, 90};

void setup() {
    Serial.begin(115200);  // a missing module is reported there (J01)
    for (int turn = 0; turn < 3; turn++) {
        for (int angle : ANGLES) {
            Serial.print("Angle: ");
            Serial.println(angle);
            servo.setAngle(angle);
            delay(1000);
        }
    }
}

void loop() {}
