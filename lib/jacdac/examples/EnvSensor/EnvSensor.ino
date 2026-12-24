// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Env Sensor: prints the temperature and the humidity every 2 seconds.
//
// Plug the module of the KittenBot Jacdac kit B into the Jacdac connector of the STeaMi board.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacEnvSensor sensor;

void setup() {
    Serial.begin(115200);  // a missing module is reported there (J01)
}

void loop() {
    Serial.print("Temperature: ");
    Serial.print(sensor.temperature());
    Serial.print(" C, humidity: ");
    Serial.print(sensor.humidity());
    Serial.println(" %");
    delay(2000);
}
