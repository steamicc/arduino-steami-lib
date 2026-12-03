// SPDX-License-Identifier: GPL-3.0-or-later
// MagneticCalibration.ino
// Interactive 2D hard-iron calibration. Slowly rotate the board flat on a table.
// Uses calibrateMinmax2d() to compute the offsets, then shows the heading quality before and
// after the calibration with calibrateQuality(), and a live heading preview.
// Demonstrates the full calibration workflow.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiLIS2MDL.h>

SteamiLIS2MDL magnetometer(Steami.wire());  // the board's internal I2C bus

static void printQuality(const char* title, const CalibrationQuality& quality) {
    Serial.println(title);
    Serial.print("  mean_xy       = (");
    Serial.print(quality.meanX, 3);
    Serial.print(", ");
    Serial.print(quality.meanY, 3);
    Serial.println(")");
    Serial.print("  mean_z        = ");
    Serial.println(quality.meanZ, 3);
    Serial.print("  std_xy        = (");
    Serial.print(quality.stdX, 3);
    Serial.print(", ");
    Serial.print(quality.stdY, 3);
    Serial.println(")");
    Serial.print("  std_z         = ");
    Serial.println(quality.stdZ, 3);
    Serial.print("  r_mean_xy     = ");
    Serial.println(quality.rMeanXY, 3);
    Serial.print("  r_std_xy      = ");
    Serial.println(quality.rStdXY, 3);
    Serial.print("  anisotropy_xy = ");
    Serial.println(quality.anisotropyXY, 3);
    Serial.println();
}

// With the default C library (Newlib Nano), snprintf() does not print floats: dtostrf()
// formats them, right-aligned on 7 characters.
static void printAngle(float value) {
    char text[16];
    dtostrf(value, 7, 2, text);
    Serial.print(text);
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
    }

    if (!magnetometer.begin()) {
        Serial.println("LIS2MDL not detected. Check the internal I2C bus.");
        while (true) {
            delay(1000);
        }
    }

    Serial.println("2D hard-iron calibration example");
    Serial.println("Keep the board flat on a table.");
    Serial.println("Slowly rotate it through full circles.");
    Serial.println();

    Serial.println("Checking heading quality before calibration...");
    printQuality("Before calibration:", magnetometer.calibrateQuality(120, 15));

    Serial.println("Starting 2D calibration now...");
    if (!magnetometer.calibrateMinmax2d(300, 20)) {
        Serial.println("Read error: calibration not changed.");
    } else if (magnetometer.unturnedAxis(true) != '\0') {
        Serial.println("An axis was not turned enough: reset the board and try again.");
    } else {
        Serial.println("Calibration done.");
    }

    Serial.println("Calibration values:");
    Serial.print("  x_off=");
    Serial.print(magnetometer.xOff, 2);
    Serial.print("  y_off=");
    Serial.print(magnetometer.yOff, 2);
    Serial.print("  x_scale=");
    Serial.print(magnetometer.xScale, 2);
    Serial.print("  y_scale=");
    Serial.println(magnetometer.yScale, 2);
    Serial.println();

    Serial.println("Checking heading quality after calibration...");
    printQuality("After calibration:", magnetometer.calibrateQuality(120, 15));

    Serial.println("Live heading preview after calibration");
    Serial.println();
}

void loop() {
    float heading = magnetometer.headingFlatOnly();

    Serial.print("Heading: ");
    printAngle(heading);
    Serial.print(" deg  Direction: ");
    Serial.println(magnetometer.directionLabel(heading));

    delay(200);
}
