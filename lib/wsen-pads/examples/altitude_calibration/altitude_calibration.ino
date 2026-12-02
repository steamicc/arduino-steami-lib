// SPDX-License-Identifier: GPL-3.0-or-later

// WSEN-PADS — calibrate the altimeter from a known altitude.
//
// At start-up the sketch measures the pressure once and deduces the
// sea-level pressure from KNOWN_ALTITUDE (barometric formula). Then it
// prints, every second, the altitude computed from that calibrated
// sea-level pressure instead of the standard 1013.25 hPa.
//
// Set KNOWN_ALTITUDE to the altitude of the place where the board starts
// (a map or a GPS gives it), then flash and open the serial monitor at
// 115200 baud.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiWsenPads.h>
#include <math.h>

SteamiWsenPads sensor(Steami.wire());  // the board's internal I2C bus

constexpr float KNOWN_ALTITUDE = 12.0f;  // metres, your location altitude

float seaLevelPressure = 0.0f;  // hPa, computed in setup()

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

    // The sensor stays in power-down: each pressureHpa() call runs a
    // one-shot measurement.
    float pressure = sensor.pressureHpa();
    if (isnan(pressure)) {
        Serial.println("WSEN-PADS read failed.");
        while (true) {
            delay(1000);
        }
    }

    // Sea-level pressure from the known altitude (barometric formula).
    seaLevelPressure = pressure / powf(1.0f - KNOWN_ALTITUDE / 44330.0f, 5.255f);

    Serial.println("Calibration:");
    Serial.print("  Measured pressure: ");
    Serial.print(pressure, 1);
    Serial.println(" hPa");
    Serial.print("  Known altitude:    ");
    Serial.print(KNOWN_ALTITUDE, 1);
    Serial.println(" m");
    Serial.print("  Sea-level pressure: ");
    Serial.print(seaLevelPressure, 1);
    Serial.println(" hPa");
    Serial.println("--------------------------------------------------");
}

void loop() {
    float pressure = sensor.pressureHpa();
    if (isnan(pressure)) {
        Serial.println("WSEN-PADS read failed.");
        delay(1000);
        return;
    }

    // Altitude from the calibrated sea-level pressure.
    float altitude = 44330.0f * (1.0f - powf(pressure / seaLevelPressure, 1.0f / 5.255f));

    // With the default C library (Newlib Nano), snprintf() does not print
    // floats: dtostrf() formats them, padded to 6 characters.
    char altitudeText[12];
    char pressureText[12];
    dtostrf(altitude, 6, 1, altitudeText);
    dtostrf(pressure, 6, 1, pressureText);
    char line[64];
    snprintf(line, sizeof(line), "Altitude: %s m | Pressure: %s hPa", altitudeText, pressureText);
    Serial.println(line);

    delay(1000);
}
