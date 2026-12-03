// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - print the relative humidity and the dew point once per
// second (115200 baud).
//
// Works on every release: the BME280 on a V1c, the WSEN-HIDS on a V1a or
// V1b. The dew point is the temperature at which the air would start to
// condense (fog on a cold window): the Magnus formula on the humidity and
// the board temperature, the one of SteamiTemperature (its calibration
// included). The closer it gets to the temperature, the more humid the air
// feels.
//
// If no sensor answers, begin() returns false and error() says why; the
// library also logs one message with its code.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiHumidity.h>

SteamiHumidity humidity;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Serial is ready as soon as Serial.begin() returns on the STeaMi.
    }

    if (humidity.begin()) {
        Serial.print("Humidity sensor: ");
        Serial.println(humidity.chip());
    } else {
        Serial.print("No humidity sensor: ");
        Serial.println(humidity.error());
    }
}

void loop() {
    if (humidity.isAvailable()) {
        Serial.print(humidity.read(), 1);
        Serial.print(" %RH, dew point ");
        Serial.print(humidity.dewPoint(), 1);
        Serial.println(" C");
    }
    delay(1000);
}
