// SPDX-License-Identifier: GPL-3.0-or-later
// LowPowerOneShot.ino
// Energy-efficient sampling for a battery-powered board: the LIS2MDL stays idle (powerOff())
// between two readings, and readOneShot() takes a single measurement every 10 s. Each reading
// prints X, Y, Z and |B| in uT and the temperature.
//
// readOneShot() gives the raw field in LSB: the sketch converts it with the sensitivity of the
// LIS2MDL, 0.15 uT/LSB. It returns {0, 0, 0} when the measurement does not come in time.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiLIS2MDL.h>

static constexpr float MAG_LSB_TO_UT = 0.15f;
static constexpr uint32_t SAMPLE_INTERVAL_MS = 10000;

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

    Serial.println("Low-power one-shot example");
    Serial.println("The sensor stays in idle mode between readings.");
    Serial.println("One sample every 10 seconds.");
    Serial.println();
}

void loop() {
    magnetometer.powerOff();
    delay(SAMPLE_INTERVAL_MS);

    MagneticField raw = magnetometer.readOneShot();
    float temperatureC = magnetometer.temperature();

    float x = raw.x * MAG_LSB_TO_UT;
    float y = raw.y * MAG_LSB_TO_UT;
    float z = raw.z * MAG_LSB_TO_UT;
    float magnitude = sqrtf(x * x + y * y + z * z);

    Serial.print("One-shot read: X=");
    Serial.print(x, 2);
    Serial.print(" uT  Y=");
    Serial.print(y, 2);
    Serial.print(" uT  Z=");
    Serial.print(z, 2);
    Serial.print(" uT  |B|=");
    Serial.print(magnitude, 2);
    Serial.print(" uT  Temp=");
    Serial.print(temperatureC, 2);
    Serial.println(" C");
}
