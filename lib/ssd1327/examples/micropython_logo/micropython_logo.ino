// SPDX-License-Identifier: GPL-3.0-or-later
// Draw the MicroPython logo (69x69 pixels), centered, with filled rectangles.
#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiSSD1327.h>

#ifndef DATA_COMMAND_DISPLAY
#define DATA_COMMAND_DISPLAY SPI_INT_MISO
#endif

SteamiSSD1327 display;

constexpr uint8_t SCREEN_SIZE = 128;
constexpr uint8_t LOGO_SIZE = 69;

void setup() {
    Serial.begin(115200);
    delay(2000);

    if (!display.begin()) {
        Serial.println("SSD1327 not found");
        while (true) {
        }
    }

    const uint8_t x = (SCREEN_SIZE - LOGO_SIZE) / 2;
    const uint8_t y = (SCREEN_SIZE - LOGO_SIZE) / 2;

    display.fill(0);
    display.fillRect(x + 0, y + 0, LOGO_SIZE, LOGO_SIZE, 15);
    display.fillRect(x + 15, y + 15, 3, 54, 0);
    display.fillRect(x + 33, y + 0, 3, 54, 0);
    display.fillRect(x + 51, y + 15, 3, 54, 0);
    display.fillRect(x + 60, y + 56, 4, 7, 0);
    display.show();
}

void loop() {}
