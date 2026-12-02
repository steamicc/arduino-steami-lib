// SPDX-License-Identifier: GPL-3.0-or-later
//
// DataLogger — log the humidity and the temperature every 5 seconds to a
// CSV file on the STeaMi USB drive and to the serial monitor.
//
// Each line holds the seconds since start-up, the humidity (%RH) and the
// temperature (C):
//
//     timestamp,humidity,temperature
//     0,45.12,23.48
//     5,45.20,23.47
//
// The DAPLink chip keeps a single user file in its external flash: the
// sketch names it DATA.CSV and appends to it, so a new run adds its lines
// after the previous ones and the timestamps start again from 0. The CSV
// header is written to the file only when the file is empty. Unplug and
// replug the board to see the new lines in DATA.CSV on the STeaMi USB drive.
//
// WARNING: with ERASE_ON_START set to true, the whole DAPLink flash is
// erased at start-up (about 20 s for a full flash). Save any data you want
// to keep first.
//
// The WSEN-HIDS (V1a and V1b; the V1c has a BME280 instead) and the
// DAPLink chip both sit on the STeaMi internal I2C bus; the drivers use the
// board's bus, Steami.wire(). Flash and open the serial monitor at 115200
// baud.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiDaplinkBridge.h>
#include <SteamiDaplinkFlash.h>
#include <SteamiWsenHids.h>

SteamiWsenHids sensor(Steami.wire());       // the board's internal I2C bus
SteamiDaplinkBridge bridge(Steami.wire());  // same bus
SteamiDaplinkFlash flash(bridge);

constexpr uint32_t LOG_PERIOD_MS = 5000;
// Set to true to erase the DAPLink flash at start-up (DESTRUCTIVE).
constexpr bool ERASE_ON_START = false;

constexpr const char* HEADER = "timestamp,humidity,temperature";

uint32_t startMs = 0;

// Print a message and stop: the logger cannot work without the sensor or
// the flash.
void halt(const char* message) {
    Serial.println(message);
    while (true) {
        delay(1000);
    }
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor.
    }

    if (!sensor.begin()) {
        halt("WSEN-HIDS not detected — check wiring and I2C address.");
    }
    if (!flash.begin()) {
        halt("DAPLink bridge not found.");
    }

    if (ERASE_ON_START) {
        if (!flash.clearFlash()) {
            halt("Could not erase the file.");
        }
        Serial.println("Flash erased.");
    }
    if (!flash.setFilename("DATA", "CSV")) {
        halt("Could not name the file.");
    }

    // The file ends at its first 0xFF byte: reading one byte is enough to
    // know whether it is empty and needs the CSV header.
    uint8_t first;
    if (flash.read(&first, 1) == 0) {
        flash.writeLine(HEADER);
    }
    Serial.println(HEADER);

    startMs = millis();
}

void loop() {
    auto reading = sensor.readOneShot();
    unsigned long elapsedS = (millis() - startMs) / 1000UL;

    // With the default C library (Newlib Nano), snprintf() does not print
    // floats: dtostrf() formats them.
    char humidityText[12];
    char temperatureText[12];
    dtostrf(reading.humidity, 1, 2, humidityText);
    dtostrf(reading.temperature, 1, 2, temperatureText);
    char line[48];
    snprintf(line, sizeof(line), "%lu,%s,%s", elapsedS, humidityText, temperatureText);

    Serial.println(line);
    if (flash.writeLine(line) != strlen(line) + 1) {
        Serial.println("Write failed (flash full?).");
    }

    delay(LOG_PERIOD_MS);
}
