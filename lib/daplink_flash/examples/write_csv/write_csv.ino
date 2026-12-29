// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Write CSV: names the user file DATA.CSV, erases it, writes a CSV header
 * and three rows, then reads the file back and prints it.
 *
 * WARNING: the content of the user file is lost at every start-up. Copy
 * the file from the STeaMi USB drive first if it matters.
 *
 * The rows are fixed values separated by ';'. Unplug the USB
 * cable and the battery, then plug the board back in, to see DATA.CSV on
 * the STeaMi USB drive. clearFlash() only erases the file in the external
 * flash: the config zone, kept in the internal flash of the DAPLink chip,
 * is not touched.
 */

#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiDaplinkBridge.h>
#include <SteamiDaplinkFlash.h>

static const char* const LINES[] = {
    "temperature;humidity;pressure",
    "25.3;48.2;1013.5",
    "25.5;47.8;1013.4",
    "25.4;48.0;1013.6",
};

SteamiDaplinkBridge bridge(Steami.wire());  // the board's internal I2C bus
SteamiDaplinkFlash flash(bridge);

static uint8_t content[256];

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for the host USB CDC to enumerate so the
        // diagnostics below aren't silently dropped.
    }

    if (!flash.begin()) {
        Serial.println("DAPLink bridge not found.");
        return;
    }
    Serial.print("WHO_AM_I: 0x");
    Serial.println(bridge.deviceId(), HEX);

    // Set filename and erase
    if (!flash.setFilename("DATA", "CSV")) {
        Serial.println("Could not name the file.");
        return;
    }
    if (!flash.clearFlash()) {
        Serial.println("Erase failed: the file does not read empty.");
        return;
    }
    Serial.println("Flash erased.");

    // Write CSV header + data
    for (const char* line : LINES) {
        if (flash.writeLine(line) != strlen(line) + 1) {
            Serial.println("Write failed (flash full?).");
            return;
        }
    }
    Serial.println("Data written.");

    // Read back
    const size_t length = flash.read(content, sizeof(content));
    Serial.println("File content:");
    Serial.write(content, length);
    Serial.println();
}

void loop() {}
