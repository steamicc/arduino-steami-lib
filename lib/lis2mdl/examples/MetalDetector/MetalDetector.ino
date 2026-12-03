// SPDX-License-Identifier: GPL-3.0-or-later
// MetalDetector.ino
// Detect nearby metal objects by monitoring field magnitude changes.
// Measure a baseline, then loop and print an alert (with intensity bar) when the magnitude
// deviates significantly. Higher-pitched and longer buzzer beep for stronger fields, like a
// real metal detector.
//
// The loop waits for the end of each beep, so a beep is always followed by 100 ms of silence
// and beeps never merge into one tone.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiLIS2MDL.h>

#ifndef SPEAKER
#define SPEAKER LED_BUILTIN
#endif

static constexpr uint16_t BASELINE_SAMPLES = 30;
static constexpr uint16_t BASELINE_DELAY_MS = 100;

static constexpr float MIN_ALERT_DELTA_UT = 8.0f;
static constexpr float MAX_ALERT_DELTA_UT = 60.0f;
static constexpr uint8_t BAR_WIDTH = 20;

SteamiLIS2MDL magnetometer(Steami.wire());  // the board's internal I2C bus

static float baselineUt = 0.0f;

// Simple text bar for the alert intensity, BAR_WIDTH characters.
static void printBar(float value, float maxValue) {
    float clamped = min(max(value, 0.0f), maxValue);
    uint8_t filled = static_cast<uint8_t>((clamped / maxValue) * BAR_WIDTH);
    for (uint8_t i = 0; i < BAR_WIDTH; ++i) {
        Serial.print(i < filled ? '#' : '-');
    }
}

// Beep higher and longer when the magnetic disturbance is larger.
static void alertTone(float deltaUt) {
    float normalized = min(deltaUt, MAX_ALERT_DELTA_UT) / MAX_ALERT_DELTA_UT;
    uint16_t frequency = static_cast<uint16_t>(800 + normalized * 2200);  // 800 -> 3000 Hz
    uint16_t durationMs = static_cast<uint16_t>(40 + normalized * 80);
    tone(SPEAKER, frequency, durationMs);
    delay(durationMs);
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

    Serial.println("LIS2MDL metal detector example");
    Serial.println("Keep the board away from metal during baseline capture.");
    Serial.println();

    float sum = 0.0f;
    for (uint16_t i = 0; i < BASELINE_SAMPLES; ++i) {
        sum += magnetometer.magnitudeUt();
        delay(BASELINE_DELAY_MS);
    }
    baselineUt = sum / BASELINE_SAMPLES;

    Serial.print("Baseline magnitude: ");
    Serial.print(baselineUt, 2);
    Serial.println(" uT");
    Serial.println("Move a metal object near the sensor.");
    Serial.println();
}

void loop() {
    float magnitude = magnetometer.magnitudeUt();
    float delta = fabsf(magnitude - baselineUt);
    bool alert = delta >= MIN_ALERT_DELTA_UT;

    Serial.print(alert ? "ALERT" : "CLEAR");
    Serial.print("  |B|=");
    Serial.print(magnitude, 2);
    Serial.print(" uT  delta=");
    Serial.print(delta, 2);
    Serial.print(" uT  [");
    printBar(delta, MAX_ALERT_DELTA_UT);
    Serial.println("]");

    if (alert) {
        alertTone(delta);
    } else {
        delay(100);
    }

    delay(100);
}
