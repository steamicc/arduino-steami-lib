// SPDX-License-Identifier: GPL-3.0-or-later

// WSEN-PADS — pressure trend for a simple weather forecast.
//
// Every 10 s the sketch reads the pressure and keeps the last 10 values.
// It compares the average of the older half with the average of the newer
// half: a rise of THRESHOLD hPa or more prints "rising" (fair weather
// coming), a drop prints "falling" (rain or wind coming), anything smaller
// prints "stable". With fewer than 2 values the trend is "N/A".
//
// Weather trends are slow: leave the board still for several minutes, or
// set READ_PERIOD_MS and THRESHOLD lower to see the trend change by moving
// the board up and down a floor.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiWsenPads.h>
#include <math.h>

SteamiWsenPads sensor(Steami.wire());  // the board's internal I2C bus

constexpr int MAX_VALUES = 10;
constexpr float THRESHOLD = 0.5f;  // sensitivity (hPa)
constexpr uint32_t READ_PERIOD_MS = 10000;

float pressureHistory[MAX_VALUES];
int historyCount = 0;

const char* trend(const float* values, int count) {
    if (count < 2) {
        return "N/A";
    }

    int half = count / 2;
    float firstSum = 0.0f;
    for (int i = 0; i < half; ++i) {
        firstSum += values[i];
    }
    float secondSum = 0.0f;
    for (int i = half; i < count; ++i) {
        secondSum += values[i];
    }
    float diff = secondSum / (count - half) - firstSum / half;

    if (fabsf(diff) < THRESHOLD) {
        return "stable";
    }
    return diff > 0.0f ? "rising" : "falling";
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for the host USB CDC to enumerate so the
        // diagnostics below aren't silently dropped.
    }

    if (!sensor.begin()) {
        Serial.println("WSEN-PADS not detected — check wiring.");
        while (true) {
            delay(1000);
        }
    }

    sensor.setContinuous(ODR_10_HZ);
    // Let the first conversion finish: the data registers are empty before.
    while (!sensor.dataReady()) {
        delay(10);
    }
}

void loop() {
    float pressure = sensor.pressureHpa();

    // Keep only the last MAX_VALUES values, oldest first.
    if (historyCount == MAX_VALUES) {
        for (int i = 1; i < MAX_VALUES; ++i) {
            pressureHistory[i - 1] = pressureHistory[i];
        }
        --historyCount;
    }
    pressureHistory[historyCount++] = pressure;

    Serial.print("P: ");
    Serial.print(pressure, 2);
    Serial.print(" hPa, Pressure is ");
    Serial.println(trend(pressureHistory, historyCount));

    delay(READ_PERIOD_MS);
}
