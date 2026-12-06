// SPDX-License-Identifier: GPL-3.0-or-later
// BasicReader.ino
// Read the raw magnetic field (X, Y, Z), its strength |B| in uT and the temperature every
// 500 ms, then print them to Serial. Simplest possible example, a good entry point.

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

    Serial.println("LIS2MDL basic read example");
    Serial.println();
}

void loop() {
    MagneticFieldUt field = magnetometer.magneticFieldUt();
    float temperatureC = magnetometer.temperature();
    float magnitude = sqrtf(field.x * field.x + field.y * field.y + field.z * field.z);

    Serial.print("Magnetic field: X=");
    Serial.print(field.x, 2);
    Serial.print(" uT  Y=");
    Serial.print(field.y, 2);
    Serial.print(" uT  Z=");
    Serial.print(field.z, 2);
    Serial.print(" uT  |B|=");
    Serial.print(magnitude, 2);
    Serial.print(" uT  Temp=");
    Serial.print(temperatureC, 2);
    Serial.println(" C");

    delay(500);
}
