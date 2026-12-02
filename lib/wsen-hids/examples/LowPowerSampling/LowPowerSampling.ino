// SPDX-License-Identifier: GPL-3.0-or-later
//
// LowPowerSampling — save energy by powering the sensor down between two
// measurements.
//
// Every 10 seconds the sketch wakes the sensor (powerOn()), takes one
// measurement (readOneShot()) and powers it down again (powerOff()). It
// prints the humidity, the temperature and how long the measurement took,
// a pattern suited to a board running on its battery.
//
// The WSEN-HIDS sits on the STeaMi internal I2C bus (V1a and V1b; the V1c
// has a BME280 instead). Flash and open the serial monitor at 115200 baud.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiWsenHids.h>

SteamiWsenHids sensor(Steami.wire());  // the board's internal I2C bus

constexpr uint32_t PERIOD_MS = 10000;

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
}

void loop() {
    uint32_t start = millis();

    // Wake the sensor, take a single measurement, then power down.
    sensor.powerOn();
    auto reading = sensor.readOneShot();
    sensor.powerOff();

    uint32_t elapsed = millis() - start;

    Serial.print("Humidity:    ");
    Serial.print(reading.humidity, 2);
    Serial.println(" %RH");
    Serial.print("Temperature: ");
    Serial.print(reading.temperature, 2);
    Serial.println(" C");
    Serial.print("Measurement: ");
    Serial.print(elapsed);
    Serial.println(" ms");
    Serial.println();

    delay(PERIOD_MS);
}
