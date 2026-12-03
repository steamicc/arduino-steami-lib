// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - light the RGB LED in red, green, then blue, half a second
// each, then make the blue blink four times with toggle() (115200 baud).
//
// Works on every release (V1a, V1b and V1c): the LED is on three pins of the
// MCU, one per colour, each on or off. Two colours on together mix: RED and
// BLUE give magenta.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiLed.h>

SteamiLed led;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Serial is ready as soon as Serial.begin() returns on the STeaMi.
    }
    Serial.println("RGB LED: red, green, blue, then blue blinks.");
}

void loop() {
    const SteamiLed::Color colours[] = {SteamiLed::RED, SteamiLed::GREEN, SteamiLed::BLUE};
    const char* const names[] = {"red", "green", "blue"};
    for (int i = 0; i < 3; i++) {
        Serial.println(names[i]);
        led.on(colours[i]);
        delay(500);
        led.off(colours[i]);
    }
    for (int i = 0; i < 8; i++) {
        led.toggle(SteamiLed::BLUE);
        delay(150);
    }
    led.off();
    delay(500);
}
