// SPDX-License-Identifier: GPL-3.0-or-later

// WSEN-PADS — one-shot mode: the sensor stays in power-down and each
// readOneShot() starts a single conversion, waits for it and returns the
// pressure (hPa) and temperature (°C). Ten readings, every 0.5 s, then
// the sketch stops.
//
// Between two readings the sensor does not convert, which saves power.
// Compare with the continuous_reader example.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiWsenPads.h>
#include <math.h>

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

    for (int i = 0; i < READINGS; ++i) {
        auto reading = sensor.readOneShot();

        if (isnan(reading.pressure)) {
            Serial.println("WSEN-PADS read failed.");
        } else {
            Serial.print("P: ");
            Serial.print(reading.pressure, 2);
            Serial.print(" hPa  T: ");
            Serial.print(reading.temperature, 2);
            Serial.println(" °C");
        }

        delay(500);
    }
}

void loop() {}
