// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Firmware version: prints the release of the DAPLink firmware, the
 * firmware of the STM32F103 that runs the USB link and the I2C bridge, on
 * the serial monitor (115200 baud).
 *
 * The release is named after its build day and a run number, for example
 * "2026-11-29.5"; a firmware built locally prints "dev". Older firmwares
 * cannot report their release over I2C: the sketch then says so, and the
 * driver sends them nothing they would not understand.
 */

#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiDaplinkBridge.h>

SteamiDaplinkBridge bridge(Steami.wire());  // the board's internal I2C bus

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for the host USB CDC to enumerate so the
        // diagnostics below aren't silently dropped.
    }

    Serial.println("=== DAPLink firmware version ===");

    if (!bridge.begin()) {
        Serial.println("DAPLink bridge not found.");
        return;
    }

    SteamiDaplinkVersion version;
    char name[24];
    if (!bridge.firmwareVersion(version) || !bridge.firmwareReleaseName(name, sizeof(name))) {
        // Every DAPLink release published before GET_VERSION ends up here.
        Serial.println("Release: unknown (DAPLink firmware too old to report it).");
        Serial.println("Update the DAPLink firmware to read its release.");
        return;
    }

    Serial.print("Release: ");
    Serial.println(name);
    Serial.print("Number:  ");
    Serial.println(static_cast<unsigned long>(version.release));
    Serial.print("Date:    ");
    Serial.println(static_cast<unsigned long>(version.date));
}

void loop() {}
