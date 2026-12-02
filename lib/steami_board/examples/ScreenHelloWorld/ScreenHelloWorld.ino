// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - the smallest screen example: clear the screen, then draw a title, a counter in
// large digits with its label, and two lines below, and show it. The counter goes up once a
// second. It is the hello_world.py example of steami_screen in micropython-steami-lib.
//
// The same sketch runs on every release: V1a/V1b have a 128 px screen with 16 grey levels, V1c a
// 240 px colour screen. The screen lays itself out for the panel it finds.
//
// screen.begin() comes first in setup(): the V1c frame buffer is 115 200 bytes in one block, and
// it is easiest to get while the heap is still empty.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiScreen.h>

SteamiScreen screen;

unsigned long counter = 0;

void setup() {
    Serial.begin(115200);  // the screen reports its errors here
    screen.begin();
}

void loop() {
    screen.clear();
    screen.title("HELLO");
    screen.subtitle("screen", "Hello world");
    screen.value(counter, nullptr, SteamiAt::CENTER, "Demo");  // no unit, the label above
    screen.show();

    counter++;
    delay(1000);
}
