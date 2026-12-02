// SPDX-License-Identifier: GPL-3.0-or-later
// Draw a 16x15 smiley stored as a 4-bit grayscale (GS4) bitmap, repeated in
// an 8x8 grid over the whole screen.
//
// GS4 is the format of the SSD1327 memory: two pixels per byte, the left
// pixel in the high nibble, so each row of 16 pixels takes 8 bytes. The
// sketch unpacks the bitmap into the framebuffer with pixel(), then sends
// the whole picture with show().
#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiSSD1327.h>

#ifndef DATA_COMMAND_DISPLAY
#define DATA_COMMAND_DISPLAY SPI_INT_MISO
#endif

SteamiSSD1327 display;

constexpr uint8_t SMILEY_W = 16;
constexpr uint8_t SMILEY_H = 15;

// clang-format off
const uint8_t SMILEY[] = {
    0x00, 0x00, 0x0F, 0xFF, 0xFF, 0x00, 0x00, 0x00,  // .....#####......
    0x00, 0x0F, 0xF0, 0x00, 0x00, 0xFF, 0x00, 0x00,  // ...##.....##....
    0x00, 0xF0, 0x00, 0x00, 0x00, 0x00, 0xF0, 0x00,  // ..#.........#...
    0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x00,  // .#...........#..
    0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x00,  // .#...........#..
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xF0,  // ###############.
    0xF0, 0xF0, 0x0F, 0xFF, 0xF0, 0x0F, 0xF0, 0xF0,  // #.#..####..##.#.
    0xF0, 0xF0, 0xFF, 0xF0, 0xF0, 0xFF, 0xF0, 0xF0,  // #.#.###.#.###.#.
    0xF0, 0x0F, 0xFF, 0x00, 0x0F, 0xFF, 0x00, 0xF0,  // #..###...###..#.
    0xF0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF0,  // #.............#.
    0x0F, 0x00, 0x00, 0x00, 0x00, 0xF0, 0x0F, 0x00,  // .#........#..#..
    0x0F, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x0F, 0x00,  // .#....####...#..
    0x00, 0xF0, 0x00, 0x00, 0x00, 0x00, 0xF0, 0x00,  // ..#.........#...
    0x00, 0x0F, 0xF0, 0x00, 0x00, 0xFF, 0x00, 0x00,  // ...##.....##....
    0x00, 0x00, 0x0F, 0xFF, 0xFF, 0x00, 0x00, 0x00,  // .....#####......
};
// clang-format on

// Copy a GS4 bitmap of w x h pixels into the framebuffer at (x, y).
void drawGs4Bitmap(const uint8_t* data, uint8_t x, uint8_t y, uint8_t w, uint8_t h) {
    const uint8_t bytesPerRow = (w + 1) / 2;
    for (uint8_t row = 0; row < h; row++) {
        for (uint8_t col = 0; col < w; col++) {
            const uint8_t byte = data[row * bytesPerRow + col / 2];
            const uint8_t level = (col % 2 == 0) ? (byte >> 4) : (byte & 0x0F);
            display.pixel(x + col, y + row, level);
        }
    }
}

void setup() {
    Serial.begin(115200);
    delay(2000);

    if (!display.begin()) {
        Serial.println("SSD1327 not found");
        while (true) {
        }
    }

    // Draw many smileys.
    for (uint8_t y = 0; y < 8; y++) {
        for (uint8_t x = 0; x < 8; x++) {
            drawGs4Bitmap(SMILEY, x * 16, y * 16, SMILEY_W, SMILEY_H);
        }
    }
    display.show();
}

void loop() {}
