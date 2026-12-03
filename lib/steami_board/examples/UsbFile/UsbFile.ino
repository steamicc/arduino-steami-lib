// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - log the temperature to the file of the STeaMi USB drive,
// TEMP.CSV, every 5 seconds for one minute (115200 baud).
//
// Works on every release (V1a, V1b and V1c): the DAPLink chip keeps the file
// in its external flash and shows it on the USB drive. This sketch modifies
// the board: it renames that file and replaces its content at each start (the
// config zone, with the board name and the calibrations, is not touched).
//
// The drive lists the file as it was when the DAPLink chip started: once the
// sketch prints "Done", unplug and replug the board, then open TEMP.CSV. With a
// battery connected, unplugging is not enough: unplug the battery as well.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiTemperature.h>
#include <SteamiUsbFile.h>
#include <stdio.h>

const int LINES = 12;  // one minute
const uint32_t PERIOD_MS = 5000;

SteamiUsbFile file;
SteamiTemperature temperature;
int written = -1;  // -1: the file is not ready

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Serial is ready as soon as Serial.begin() returns on the STeaMi.
    }

    if (!file.begin()) {
        Serial.println("The DAPLink bridge does not answer: nothing written.");
        return;
    }
    if (!file.setName("TEMP", "CSV")) {
        Serial.println("The file could not be renamed.");
        return;
    }
    Serial.println("Erasing TEMP.CSV...");
    if (!file.clear() || !file.writeLine("seconds,celsius")) {
        Serial.println("The file could not be erased or written.");
        return;
    }
    written = 0;
}

void loop() {
    if (written < 0 || written >= LINES) {
        return;
    }
    // The printf of the STM32 core leaves floats out: dtostrf() formats them.
    char celsius[16];
    dtostrf(temperature.read(), 1, 2, celsius);
    char line[32];
    snprintf(line, sizeof(line), "%lu,%s", static_cast<unsigned long>(millis() / 1000), celsius);
    if (file.writeLine(line)) {
        Serial.println(line);
        written++;
    } else {
        Serial.println("Write failed: the file is full or the bridge does not answer.");
        written = LINES;
    }
    if (written == LINES) {
        Serial.println("Done: unplug and replug the board, then open TEMP.CSV.");
        return;
    }
    delay(PERIOD_MS);
}
