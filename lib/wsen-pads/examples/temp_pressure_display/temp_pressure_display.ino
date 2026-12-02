// SPDX-License-Identifier: GPL-3.0-or-later

// WSEN-PADS — show temperature and pressure with units and a text bar
// graph made of # characters, for example:
//
//     T: 22.4°C [##########----------] | P:1013.2hPa [##########----------]
//
// The temperature bar spans 15–30 °C and the pressure bar 960–1060 hPa.
// Every second the line is rewritten in place with a carriage return
// ('\r'), as a terminal does: the PlatformIO monitor opened by
// make flash-wsen-pads/temp_pressure_display updates the line in place. A
// serial monitor that does not handle '\r' may instead show the readings
// one after the other.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiWsenPads.h>
#include <math.h>

SteamiWsenPads sensor(Steami.wire());  // the board's internal I2C bus

constexpr float TEMP_MIN = 15.0f;
constexpr float TEMP_MAX = 30.0f;
constexpr float PRESS_MIN = 960.0f;
constexpr float PRESS_MAX = 1060.0f;
constexpr int BAR_WIDTH = 20;

// Writes "[####------]" into `out` (BAR_WIDTH + 3 bytes at least).
void barGraph(float value, float vmin, float vmax, char* out) {
    // Clamp value
    if (value < vmin) {
        value = vmin;
    } else if (value > vmax) {
        value = vmax;
    }

    float ratio = (value - vmin) / (vmax - vmin);
    int filled = static_cast<int>(ratio * BAR_WIDTH);

    out[0] = '[';
    for (int i = 0; i < BAR_WIDTH; ++i) {
        out[i + 1] = i < filled ? '#' : '-';
    }
    out[BAR_WIDTH + 1] = ']';
    out[BAR_WIDTH + 2] = '\0';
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
}

void loop() {
    // The sensor stays in power-down: read() runs a one-shot measurement.
    auto reading = sensor.read();
    if (isnan(reading.pressure)) {
        Serial.println("\nWSEN-PADS read failed.");
        delay(1000);
        return;
    }

    char tempBar[BAR_WIDTH + 3];
    char pressBar[BAR_WIDTH + 3];
    barGraph(reading.temperature, TEMP_MIN, TEMP_MAX, tempBar);
    barGraph(reading.pressure, PRESS_MIN, PRESS_MAX, pressBar);

    // With the default C library (Newlib Nano), snprintf() does not print
    // floats: dtostrf() formats them, padded to 5 and 6 characters.
    char tempText[12];
    char pressText[12];
    dtostrf(reading.temperature, 5, 1, tempText);
    dtostrf(reading.pressure, 6, 1, pressText);

    char line[96];
    snprintf(line, sizeof(line), "\rT:%s°C %s | P:%shPa %s", tempText, tempBar, pressText,
             pressBar);
    Serial.print(line);

    delay(1000);
}
