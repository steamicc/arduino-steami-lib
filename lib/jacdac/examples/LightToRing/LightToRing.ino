// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Light Sensor and RGB Ring: the more light on the sensor, the bluer the ring.
//
// Plug both modules of the KittenBot Jacdac kit A into the Jacdac connector of the STeaMi board
// (through the hub of the kit).

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacLightSensor sensor;
JacdacRgbRing ring;

void setup() {
    Serial.begin(115200);  // a missing module is reported there (J01)
}

void loop() {
    // Without the sensor, lightLevel() is nan and fill() does nothing.
    ring.fill(0, 0, sensor.lightLevel() * 255 / 100);
    delay(100);
}
