// SPDX-License-Identifier: GPL-3.0-or-later
// FieldMap.ino
// Spatial field mapping: print X, Y, Z and |B| in uT as a table, one row every 500 ms, with
// the range [min, max] seen so far on each axis. Move the board around to see how the field
// changes and how much of it you have explored.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiLIS2MDL.h>

SteamiLIS2MDL magnetometer(Steami.wire());  // the board's internal I2C bus

static float xMin = 1e9f, yMin = 1e9f, zMin = 1e9f;
static float xMax = -1e9f, yMax = -1e9f, zMax = -1e9f;

static void updateMinmax(float value, float& currentMin, float& currentMax) {
    currentMin = min(currentMin, value);
    currentMax = max(currentMax, value);
}

// "[min, max]" right-aligned on 17 characters. With the default C library (Newlib Nano),
// snprintf() does not print floats: dtostrf() formats them.
static void printRange(float low, float high) {
    char lowText[12];
    char highText[12];
    dtostrf(low, 1, 2, lowText);
    dtostrf(high, 1, 2, highText);
    char range[32];
    snprintf(range, sizeof(range), "[%s, %s]", lowText, highText);
    char cell[40];
    snprintf(cell, sizeof(cell), " %17s", range);
    Serial.print(cell);
}

static void printValue(float value, uint8_t width) {
    char text[16];
    dtostrf(value, width, 2, text);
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

    Serial.println("Field map example");
    Serial.println("Move the board around and watch how the field changes.");
    Serial.println();

    char header[96];
    int length = snprintf(header, sizeof(header), "%8s %8s %8s %10s   %17s %17s %17s", "X(uT)",
                          "Y(uT)", "Z(uT)", "|B|(uT)", "X range", "Y range", "Z range");
    Serial.println(header);
    for (int i = 0; i < length; ++i) {
        Serial.print('-');
    }
    Serial.println();
}

void loop() {
    MagneticFieldUt field = magnetometer.magneticFieldUt();
    if (isnan(field.x)) {
        Serial.println("Read error.");
        delay(500);
        return;
    }
    float magnitude = sqrtf(field.x * field.x + field.y * field.y + field.z * field.z);

    updateMinmax(field.x, xMin, xMax);
    updateMinmax(field.y, yMin, yMax);
    updateMinmax(field.z, zMin, zMax);

    printValue(field.x, 8);
    Serial.print(' ');
    printValue(field.y, 8);
    Serial.print(' ');
    printValue(field.z, 8);
    Serial.print(' ');
    printValue(magnitude, 10);
    Serial.print("  ");
    printRange(xMin, xMax);
    printRange(yMin, yMax);
    printRange(zMin, zMax);
    Serial.println();

    delay(500);
}
