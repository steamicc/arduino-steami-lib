// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Slider and RGB Ring: the slider sets the blue of the ring; the ring goes off without
// the slider.
//
// Plug both modules of the KittenBot Jacdac kit A into the Jacdac connector of the STeaMi board
// (through the hub of the kit).

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacRgbRing ring;
JacdacSlider slider;

void setup() {
    Serial.begin(115200);  // a missing module is reported there (J01)
}

void loop() {
    if (slider.isConnected()) {
        ring.fill(0, 0, slider.position() * 255 / 100);
    } else {
        ring.clear();
    }
    delay(50);
}
