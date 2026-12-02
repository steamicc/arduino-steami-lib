// SPDX-License-Identifier: GPL-3.0-or-later
// Print "Hello World !" in the middle of the screen.
#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiSSD1327.h>

#ifndef DATA_COMMAND_DISPLAY
#define DATA_COMMAND_DISPLAY SPI_INT_MISO
#endif

SteamiSSD1327 display;

void setup() {
    Serial.begin(115200);
    delay(2000);

    if (!display.begin()) {
        Serial.println("SSD1327 not found");
        while (true) {
        }
    }

    // The built-in font is 5x7 with a 6-pixel step: the 13 characters take
    // 78 pixels, so x = 25 centers the text on the 128-pixel-wide screen.
    display.text("Hello World !", 25, 60, 15);
    display.show();
}

void loop() {}
