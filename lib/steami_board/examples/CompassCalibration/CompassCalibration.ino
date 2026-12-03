// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - calibrate the compass and keep the calibration after a reset
// (115200 baud).
//
// Works on every release (V1a, V1b and V1c): the LIS2MDL. Press A, then turn
// the board slowly in every direction for 12 seconds. calibrate(12, true)
// measures the calibration and saves it in the board config (key "cm"):
// after a reset, the compass applies it again by itself. Press B to calibrate
// without saving (the calibration then lives in RAM only).
//
// Saving modifies the board: the config zone is erased and written again. The
// other settings it holds (board name, revision, other calibrations) are read
// first and kept. When the board was not turned enough on an axis,
// calibrate() returns false, with or without saving, and nothing is saved.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiButtons.h>
#include <SteamiCompass.h>
#include <math.h>

SteamiCompass compass;
SteamiButtons buttons;

void calibrate(bool save) {
    Serial.println("Calibrating for 12 s: turn the board in every direction...");
    if (compass.calibrate(12, save)) {
        Serial.println(save ? "Calibration saved: it stays after a reset."
                            : "Calibration done (in RAM only).");
    } else if (save) {
        Serial.println(
            "Not saved: the board was not turned enough, a reading failed, or the config zone "
            "could not be written.");
    } else {
        Serial.println("Calibration failed: the board was not turned enough, or a reading failed.");
    }
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Serial is ready as soon as Serial.begin() returns on the STeaMi.
    }

    if (compass.begin()) {
        Serial.println("Press A to calibrate and save, B to calibrate without saving.");
    } else {
        Serial.print("No compass: ");
        Serial.println(compass.error());
    }
    buttons.begin();
}

void loop() {
    static uint32_t lastPrint = 0;

    if (buttons.wasPressed(SteamiButton::A)) {
        calibrate(true);
    } else if (buttons.wasPressed(SteamiButton::B)) {
        calibrate(false);
    }

    if (millis() - lastPrint >= 1000) {
        lastPrint = millis();
        const float heading = compass.heading();
        if (!isnan(heading)) {
            Serial.print(lroundf(heading) % 360);
            Serial.print(" deg ");
            Serial.println(compass.direction());
        }
    }
    delay(5);
}
