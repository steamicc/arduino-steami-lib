// SPDX-License-Identifier: GPL-3.0-or-later

// WSEN-PADS — continuous mode: the sensor converts by itself at 10 Hz and
// the sketch reads the latest pressure (hPa) and temperature (°C) ten
// times, every 0.5 s, then stops.
//
// In continuous mode pressureHpa() and temperature() return the last
// conversion at once, without triggering a measurement. Compare with the
// one_shot_reader example, where each reading starts a new conversion.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiWsenPads.h>

SteamiWsenPads sensor(Steami.wire());  // the board's internal I2C bus

constexpr int READINGS = 10;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for the host USB CDC to enumerate so the
        // diagnostics below aren't silently dropped.
    }

    if (!sensor.begin()) {
        Serial.println("WSEN-PADS not detected — check wiring.");
        while (true) {
            delay(1000);
        }
    }

    sensor.setContinuous(ODR_10_HZ);
    // Let the first conversion finish: the data registers are empty before.
    while (!sensor.dataReady()) {
        delay(10);
    }

    for (int i = 0; i < READINGS; ++i) {
        float pressure = sensor.pressureHpa();
        float temperature = sensor.temperature();

        Serial.print("P: ");
        Serial.print(pressure, 2);
        Serial.print(" hPa  T: ");
        Serial.print(temperature, 2);
        Serial.println(" °C");

        delay(500);
    }
}

void loop() {}
