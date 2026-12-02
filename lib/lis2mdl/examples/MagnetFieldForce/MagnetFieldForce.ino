// SPDX-License-Identifier: GPL-3.0-or-later
// MagnetFieldForce.ino
// Print the strength of the magnetic field, |B| in uT, every 100 ms. Bring a magnet close to
// the board to watch it rise. The Earth's field alone gives about 25 to 65 uT.
//
// magnitudeUt() works on the raw field, without the min/max calibration: there is no
// calibration step to do first.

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
}

void loop() {
    float fieldStrength = magnetometer.magnitudeUt();

    Serial.print("Magnetic field: ");
    Serial.print(fieldStrength, 2);
    Serial.println(" uT");

    delay(100);
}
