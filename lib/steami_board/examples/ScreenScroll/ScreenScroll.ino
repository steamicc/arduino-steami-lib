// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - scroll a long text from right to left across the middle of the screen, like the
// micro:bit's display.scroll(), then again in green and faster. The same example as MicroPython's
// scroll_text.py of steami_screen. Each pass takes (screen width + 8 x characters) / 2 frames,
// 80 ms apart by default and 30 ms for the second text: the first text (49 characters) lasts
// about 21 s on the 128 px screen and 25 s on the 240 px one, the second (16 characters) about
// 4 s and 5.5 s.
//
// The same sketch runs on every release: V1a/V1b have a 128 px screen with 16 grey levels, V1c a
// 240 px colour screen. The text moves 2 px per frame on both. scroll() sends only the rows of
// the line to the screen and leaves them black when it returns, so it suits a black background.
//
// screen.begin() comes first in setup(): the V1c frame buffer is 115 200 bytes in one block, and
// it is easiest to get while the heap is still empty.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiScreen.h>

SteamiScreen screen;

void setup() {
    Serial.begin(115200);  // the screen reports its errors here
    screen.begin();
    screen.clear();
    screen.show();  // scroll() only updates the text band
}

void loop() {
    screen.scroll("Hello STeaMi, this text scrolls across the screen");
    delay(500);

    screen.scroll("Faster, in green", 30, SteamiRgb(0, 255, 0));
    delay(500);
}
