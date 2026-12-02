// SPDX-License-Identifier: GPL-3.0-or-later
//
// OneShotMode — take 10 single measurements, one per second, with
// readOneShot(). The sensor sleeps between two measurements.
//
// The WSEN-HIDS sits on the STeaMi internal I2C bus (V1a and V1b; the V1c
// has a BME280 instead). Flash and open the serial monitor at 115200 baud.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiWsenHids.h>

SteamiWsenHids sensor(Steami.wire());  // the board's internal I2C bus

constexpr int MEASUREMENTS = 10;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor.
    }

    if (!sensor.begin()) {
        Serial.println("WSEN-HIDS not detected — check wiring and I2C address.");
        while (true) {
            delay(1000);
        }
    }

    for (int i = 0; i < MEASUREMENTS; i++) {
        // Wake up, measure once, back to sleep.
        auto reading = sensor.readOneShot();

        Serial.print("Humidity: ");
        Serial.print(reading.humidity, 2);
        Serial.println(" %RH");
        Serial.print("Temperature: ");
        Serial.print(reading.temperature, 2);
        Serial.println(" C");
        Serial.println();

        delay(1000);
    }
}

void loop() {
    // Nothing to do: the 10 measurements are taken in setup().
}
