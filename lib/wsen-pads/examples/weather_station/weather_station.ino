// SPDX-License-Identifier: GPL-3.0-or-later

// WSEN-PADS — weather station: read the pressure and the temperature every
// 5 s, print them and log them to a CSV file on the STeaMi USB drive.
//
// The DAPLink chip keeps a single user file in its external flash. The
// sketch names it WSTATION.CSV, erases it, writes the header line, then
// appends one line per reading (temperature in °C, pressure in hPa):
//
//     temperature;pressure
//     22.4;1013.2
//
// WARNING: with ERASE_ON_START set to true (the default), every start-up
// erases the user file, whatever its name: copy it from the STeaMi USB
// drive first if it matters. Set ERASE_ON_START to false to append to the
// file instead (the header is then written only when the file is empty).
//
// Unplug and replug the board to see the new lines in WSTATION.CSV on the
// STeaMi USB drive. Each reading is also printed to the serial monitor
// (115200 baud).
//
// The WSEN-PADS and the DAPLink chip both sit on the STeaMi internal I2C
// bus; the drivers use the board's bus, Steami.wire().

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiDaplinkBridge.h>
#include <SteamiDaplinkFlash.h>
#include <SteamiWsenPads.h>

SteamiWsenPads sensor(Steami.wire());       // the board's internal I2C bus
SteamiDaplinkBridge bridge(Steami.wire());  // same bus
SteamiDaplinkFlash flash(bridge);

constexpr uint32_t LOG_PERIOD_MS = 5000;
constexpr bool ERASE_ON_START = true;

// Print a message and stop: the station cannot work without the sensor or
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
        // Wait up to 2 s for the host USB CDC to enumerate so the
        // diagnostics below aren't silently dropped.
    }

    if (!sensor.begin()) {
        halt("WSEN-PADS not detected — check wiring.");
    }
    if (!flash.begin()) {
        halt("DAPLink bridge not found.");
    }

    sensor.setContinuous(ODR_10_HZ);

    // Set filename and erase
    if (!flash.setFilename("WSTATION", "CSV")) {
        halt("Could not name the file.");
    }
    if (ERASE_ON_START) {
        if (!flash.clearFlash()) {
            halt("Could not erase the file.");
        }
        Serial.println("Flash erased.");
    }

    // The file ends at its first 0xFF byte: reading one byte is enough to
    // know whether it is empty and needs the CSV header.
    uint8_t first;
    if (flash.read(&first, 1) == 0) {
        flash.writeLine("temperature;pressure");
    }

    // Let the first conversion finish: the data registers are empty before.
    while (!sensor.dataReady()) {
        delay(10);
    }
}

void loop() {
    float pressure = sensor.pressureHpa();
    float temperature = sensor.temperature();

    Serial.print("P: ");
    Serial.print(pressure, 2);
    Serial.print(" hPa  T: ");
    Serial.print(temperature, 2);
    Serial.println(" °C");

    // With the default C library (Newlib Nano), snprintf() does not print
    // floats: dtostrf() formats them.
    char temperatureText[12];
    char pressureText[12];
    dtostrf(temperature, 1, 1, temperatureText);
    dtostrf(pressure, 1, 1, pressureText);
    char line[32];
    snprintf(line, sizeof(line), "%s;%s", temperatureText, pressureText);

    if (flash.writeLine(line) != strlen(line) + 1) {
        Serial.println("Write failed (flash full?).");
    }

    delay(LOG_PERIOD_MS);
}
