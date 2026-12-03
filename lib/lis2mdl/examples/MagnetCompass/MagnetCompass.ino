// SPDX-License-Identifier: GPL-3.0-or-later
// MagnetCompass.ino
// Minimal console compass: a 3D min/max calibration, then the heading and its direction label
// (N, NE, E, ...) every 100 ms. Keep the board flat while reading the heading.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiLIS2MDL.h>

SteamiLIS2MDL magnetometer(Steami.wire());  // the board's internal I2C bus

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
    }

    if (!magnetometer.begin()) {
        Serial.println("LIS2MDL not detected. Check the internal I2C bus.");
        while (true) {
            delay(1000);
        }
    }

    Serial.println("Calibrate the magnetometer by moving it in a figure-eight pattern.");
    if (!magnetometer.calibrateMinmax3d()) {
        Serial.println("Read error: calibration not changed.");
    } else if (magnetometer.unturnedAxis() != '\0') {
        Serial.println("An axis was not turned enough: reset the board and try again.");
    } else {
        Serial.println("Calibration complete.");
    }
}

void loop() {
    float angle = magnetometer.headingFlatOnly();
    const char* direction = magnetometer.directionLabel(angle);

    Serial.print("Heading: ");
    Serial.print(angle, 1);
    Serial.print(" deg - ");
    Serial.println(direction);

    delay(100);
}
