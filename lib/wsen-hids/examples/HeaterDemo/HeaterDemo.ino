// SPDX-License-Identifier: GPL-3.0-or-later
//
// HeaterDemo — show the effect of the built-in heater (enableHeater()).
//
// The sketch measures once, switches the heater on for 1 s, measures again,
// switches the heater off, then prints the change in humidity and
// temperature. The heater warms the sensor and dries out condensation: the
// temperature should rise and the humidity drop. Let the chip cool down
// before trusting the next measurements.
//
// The WSEN-HIDS sits on the STeaMi internal I2C bus (V1a and V1b; the V1c
// has a BME280 instead). Flash and open the serial monitor at 115200 baud.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiWsenHids.h>

SteamiWsenHids sensor(Steami.wire());  // the board's internal I2C bus

constexpr uint32_t HEATER_MS = 1000;

void printReading(const SteamiWsenHids::ReadResult& reading) {
    Serial.print("Humidity: ");
    Serial.print(reading.humidity, 2);
    Serial.println(" %RH");
    Serial.print("Temperature: ");
    Serial.print(reading.temperature, 2);
    Serial.println(" C");
    Serial.println();
}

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

    // Read before the heater.
    auto before = sensor.readOneShot();
    Serial.println("Before heater:");
    printReading(before);

    Serial.println("Heater ON...");
    sensor.enableHeater(true);
    delay(HEATER_MS);

    // New reading, heater still on.
    auto after = sensor.readOneShot();

    sensor.enableHeater(false);
    Serial.println("Heater OFF");
    Serial.println();

    Serial.println("After heater:");
    printReading(after);

    Serial.print("Delta humidity: ");
    Serial.print(after.humidity - before.humidity, 2);
    Serial.println(" %RH");
    Serial.print("Delta temperature: ");
    Serial.print(after.temperature - before.temperature, 2);
    Serial.println(" C");
}

void loop() {
    // Nothing to do: the demo runs once in setup().
}
