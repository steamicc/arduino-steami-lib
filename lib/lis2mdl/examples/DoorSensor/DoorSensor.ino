// SPDX-License-Identifier: GPL-3.0-or-later
// DoorSensor.ino
// Detect a door opening and closing with a magnet fixed on the door, next to the board.
// The sketch first measures the field with the door closed (60 readings, 6 s). Then it prints
// "Door opened" when |B| drops by OPEN_DROP_UT or more, and "Door closed" when the drop comes
// back under CLOSE_RECOVER_UT. The gap between the two thresholds keeps the state from
// flickering at the limit. Each change carries the time since the baseline, t+...s.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiLIS2MDL.h>

static constexpr uint16_t BASELINE_SAMPLES = 60;
static constexpr float OPEN_DROP_UT = 10.0f;
static constexpr float CLOSE_RECOVER_UT = 6.0f;

SteamiLIS2MDL magnetometer(Steami.wire());  // the board's internal I2C bus

static float baselineUt = 0.0f;
static uint32_t startMs = 0;
static bool doorOpen = false;

static void stop(const char* message) {
    Serial.println(message);
    while (true) {
        delay(1000);
    }
}

static void printChange(const char* event, float magnitude, float drop) {
    Serial.print("[t+");
    Serial.print((millis() - startMs) / 1000.0f, 1);
    Serial.print("s] ");
    Serial.print(event);
    Serial.print("  |B|=");
    Serial.print(magnitude, 2);
    Serial.print(" uT  drop=");
    Serial.print(drop, 2);
    Serial.println(" uT");
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
    }

    if (!magnetometer.begin()) {
        stop("LIS2MDL not detected. Check the internal I2C bus.");
    }

    Serial.println("Door sensor example");
    Serial.println(
        "Place the board with the door closed and the magnet in its normal closed position.");
    Serial.println("Measuring closed-door baseline...");
    Serial.println();

    float sum = 0.0f;
    for (uint16_t i = 0; i < BASELINE_SAMPLES; ++i) {
        float magnitude = magnetometer.magnitudeUt();
        if (isnan(magnitude)) {
            stop("Read error: no baseline.");
        }
        sum += magnitude;
        delay(100);
    }
    baselineUt = sum / BASELINE_SAMPLES;
    startMs = millis();

    Serial.print("Closed baseline: ");
    Serial.print(baselineUt, 2);
    Serial.println(" uT");
    Serial.println("Monitoring door state changes...");
    Serial.println();
}

void loop() {
    float magnitude = magnetometer.magnitudeUt();
    float drop = baselineUt - magnitude;

    if (!doorOpen && drop >= OPEN_DROP_UT) {
        doorOpen = true;
        printChange("Door opened", magnitude, drop);
    } else if (doorOpen && drop <= CLOSE_RECOVER_UT) {
        doorOpen = false;
        printChange("Door closed", magnitude, drop);
    }

    delay(200);
}
