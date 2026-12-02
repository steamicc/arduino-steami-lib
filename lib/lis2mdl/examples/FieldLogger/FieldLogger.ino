// SPDX-License-Identifier: GPL-3.0-or-later
// FieldLogger.ino
// Log the magnetic field X, Y, Z, its strength |B| and the temperature for 60 s, one CSV line
// a second, to the serial monitor and to the LIS2MDL.CSV file of the STeaMi USB drive:
//
//   timestamp_s,x_ut,y_ut,z_ut,magnitude_ut,temperature_c
//
// The DAPLink chip keeps a single user file in its external flash: each run appends a header
// line and its own lines, with the seconds starting again from 0. Set ERASE_FLASH_ON_START to
// true to start from an empty file (DESTRUCTIVE, erasing a full flash takes about 20 s).
// Unplug and replug the board to see the new lines in the file, then open it in a spreadsheet.
//
// The LIS2MDL and the DAPLink chip both sit on the board's internal I2C bus, Steami.wire().

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiDaplinkBridge.h>
#include <SteamiDaplinkFlash.h>
#include <SteamiLIS2MDL.h>

static constexpr bool ERASE_FLASH_ON_START = false;
static constexpr uint32_t LOG_DURATION_S = 60;
static constexpr uint32_t SAMPLE_PERIOD_MS = 1000;

SteamiLIS2MDL magnetometer(Steami.wire());  // the board's internal I2C bus
SteamiDaplinkBridge bridge(Steami.wire());  // same bus
SteamiDaplinkFlash flash(bridge);

static uint32_t startMs = 0;
static bool logging = true;

static void stop(const char* message) {
    Serial.println(message);
    while (true) {
        delay(1000);
    }
}

// Prints the line and appends it to the file.
static void logLine(const char* line) {
    Serial.println(line);
    if (flash.writeLine(line) != strlen(line) + 1) {
        Serial.println("Write failed (flash full?).");
    }
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
    }

    if (!magnetometer.begin()) {
        stop("LIS2MDL not detected. Check the internal I2C bus.");
    }
    if (!flash.begin()) {
        stop("DAPLink bridge not found.");
    }

    if (ERASE_FLASH_ON_START) {
        if (!flash.clearFlash()) {
            stop("Could not erase the flash.");
        }
        Serial.println("Flash erased.");
    }
    if (!flash.setFilename("LIS2MDL", "CSV")) {
        stop("Could not name the file.");
    }

    startMs = millis();
    logLine("timestamp_s,x_ut,y_ut,z_ut,magnitude_ut,temperature_c");
}

void loop() {
    if (!logging) {
        return;
    }

    uint32_t elapsedS = (millis() - startMs) / 1000UL;
    MagneticFieldUt field = magnetometer.magneticFieldUt();
    float magnitude = magnetometer.magnitudeUt();
    float temperatureC = magnetometer.temperature();

    // With the default C library (Newlib Nano), snprintf() does not print floats: dtostrf()
    // formats them.
    char x[12];
    char y[12];
    char z[12];
    char b[12];
    char t[12];
    dtostrf(field.x, 1, 2, x);
    dtostrf(field.y, 1, 2, y);
    dtostrf(field.z, 1, 2, z);
    dtostrf(magnitude, 1, 2, b);
    dtostrf(temperatureC, 1, 2, t);

    char line[80];
    snprintf(line, sizeof(line), "%lu,%s,%s,%s,%s,%s", static_cast<unsigned long>(elapsedS), x, y,
             z, b, t);
    logLine(line);

    if (elapsedS >= LOG_DURATION_S) {
        logging = false;
        Serial.println();
        Serial.println("Logging complete.");
        Serial.println("The CSV file is available from the DAPLink USB mass storage.");
        return;
    }

    delay(SAMPLE_PERIOD_MS);
}
