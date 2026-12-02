// SPDX-License-Identifier: GPL-3.0-or-later

// WSEN-PADS — watch the pressure and print an alert when it drops below a
// threshold (a falling barometer often announces a storm).
//
// The sensor runs in continuous mode at 10 Hz and the sketch checks the
// pressure every second. It prints one ALERT line when the pressure goes
// below PRESSURE_ALERT_HPA, and one INFO line when it comes back above.
//
// Change PRESSURE_ALERT_HPA to a value just under the current pressure to
// see the alert, for instance by carrying the board up a few floors.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiWsenPads.h>

SteamiWsenPads sensor(Steami.wire());  // the board's internal I2C bus

constexpr int PRESSURE_ALERT_HPA = 1000;     // Alert threshold
constexpr uint32_t READ_INTERVAL_MS = 1000;  // Time between readings

bool alertActive = false;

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
    // Let the first conversion finish: the data registers are empty before
    // and would read as 0 hPa, a false alert.
    while (!sensor.dataReady()) {
        delay(10);
    }

    Serial.println("Pressure monitor started");
    Serial.print("Alert threshold: ");
    Serial.print(PRESSURE_ALERT_HPA);
    Serial.println(" hPa");
}

void loop() {
    float pressure = sensor.pressureHpa();

    // Threshold detection
    if (pressure < PRESSURE_ALERT_HPA) {
        if (!alertActive) {
            Serial.print("ALERT: pressure dropped below ");
            Serial.print(PRESSURE_ALERT_HPA);
            Serial.println(" hPa");
            alertActive = true;
        }
    } else {
        if (alertActive) {
            Serial.print("INFO: pressure back above ");
            Serial.print(PRESSURE_ALERT_HPA);
            Serial.println(" hPa");
        }
        alertActive = false;
    }

    delay(READ_INTERVAL_MS);
}
