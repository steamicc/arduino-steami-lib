// SPDX-License-Identifier: GPL-3.0-or-later
//
// SteamiConfig — erase the DAPLink config zone, after a confirmation on the
// buttons. Output on the serial monitor (115200 baud).
//
// The config zone holds the board name and revision, the calibrations (the
// temperature, magnetometer and accelerometer ones) and the boot counter.
// Erasing it loses them all: the board reads its settings from the zone again
// only once a calibrate_* example has written a new one.
//
// Use it when a calibrate_* example refuses the zone ("The config zone does
// not hold valid JSON"): a zone that no longer holds valid JSON can only be
// written again once it is erased.
//
// The sketch says what it is going to do on the serial monitor, then waits
// 10 s for a press: A erases the zone, B (or any other button, or no press at
// all) cancels, and nothing is erased. Same checks and messages as
// erase_config.py in the MicroPython steami_config library.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiButtons.h>
#include <SteamiDaplinkBridge.h>

SteamiDaplinkBridge bridge(Steami.wire());  // the board's internal I2C bus
SteamiButtons buttons;

const uint32_t CONFIRM_TIMEOUT_MS = 10000;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for the host USB CDC to enumerate so the
        // diagnostics below aren't silently dropped.
    }

    if (!Steami.begin()) {
        Serial.println(
            "Unknown board release: call Steami.begin(SteamiRelease::V1C) (or V1B, V1A).");
        return;
    }
    if (!bridge.begin()) {
        Serial.println("DAPLink bridge not detected.");
        return;
    }
    buttons.begin();  // A, B and MENU work even when the D-pad does not answer

    Serial.println("=== Erase the config zone ===\n");

    if (!bridge.hasConfigZone()) {
        Serial.println("No config zone: update the DAPLink firmware of the board.");
        return;
    }

    Serial.println(
        "This erases the whole DAPLink config zone: the board name and revision, the "
        "calibrations and the boot counter are lost.");
    Serial.println("Press A within 10 s to erase it; B (or no press) cancels.");

    const SteamiButton pressed = buttons.waitForPress(CONFIRM_TIMEOUT_MS);
    if (pressed == SteamiButton::NONE) {
        Serial.println("No press for 10 s: nothing erased.");
        return;
    }
    if (pressed != SteamiButton::A) {
        Serial.println("Cancelled: nothing erased.");
        return;
    }

    Serial.println("Erasing the config zone...");
    if (!bridge.clearConfig()) {
        Serial.println("The erase failed: the zone may be partly erased.");
        Serial.println("Run this sketch again.");
        return;
    }
    Serial.println(
        "Config zone erased: it is empty now. Run a calibrate_* example to write a new one.");
}

void loop() {}
