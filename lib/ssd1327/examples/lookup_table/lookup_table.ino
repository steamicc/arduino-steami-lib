// SPDX-License-Identifier: GPL-3.0-or-later
// Grayscale lookup table: draw 16 horizontal gray bands, then load four
// custom grayscale tables one after the other with lookup(), and go back
// to the default linear table with linearLookup(). The picture in the
// framebuffer does not change: only the brightness of each gray level does.
//
// A table gives the pulse widths of gray levels 1 to 15, in increasing
// order (level 0 has none).
#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiSSD1327.h>

#ifndef DATA_COMMAND_DISPLAY
#define DATA_COMMAND_DISPLAY SPI_INT_MISO
#endif

SteamiSSD1327 display;

const uint8_t MORE_DARK_SHADES[15] = {0, 2, 3, 4, 5, 6, 7, 8, 10, 13, 16, 19, 22, 25, 28};
const uint8_t MORE_LIGHT_SHADES[15] = {0, 2, 5, 8, 11, 14, 16, 19, 22, 23, 24, 25, 26, 27, 28};
const uint8_t STEPS[15] = {0, 2, 3, 6, 7, 10, 11, 14, 15, 19, 20, 23, 24, 27, 28};
const uint8_t EVEN_MORE_DARK_SHADES[15] = {0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 20, 28};

void setup() {
    Serial.begin(115200);
    delay(2000);

    if (!display.begin()) {
        Serial.println("SSD1327 not found");
        while (true) {
        }
    }

    // Grayscale bands, from black at the top to white at the bottom.
    display.fill(0);
    for (uint8_t r = 0; r < 16; r++) {
        display.fillRect(0, r * 8, 128, 8, r);
    }
    display.show();
    Serial.println("Grayscale bands");
    delay(1000);

    display.lookup(MORE_DARK_SHADES);
    Serial.println("More dark shades");
    delay(1000);

    display.lookup(MORE_LIGHT_SHADES);
    Serial.println("More light shades");
    delay(1000);

    display.lookup(STEPS);
    Serial.println("Steps");
    delay(1000);

    display.lookup(EVEN_MORE_DARK_SHADES);
    Serial.println("Even more dark shades");
    delay(1000);

    display.linearLookup();
    Serial.println("Back to the default linear scale");
    delay(1000);
}

void loop() {}
