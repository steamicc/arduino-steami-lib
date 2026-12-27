// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "SteamiSSD1327_const.h"

// SSD1327 greyscale OLED, 16 levels, two pixels per byte of the frame buffer.
//
// Shared with CODAL: a class per platform gives writeCmd() and writeData().
class SSD1327 {
   public:
    SSD1327(uint8_t width = 128, uint8_t height = 128);
    ~SSD1327();

    bool begin();
    void show();
    // Send only the rows y .. y + h - 1 of the frame, clipped to the panel;
    // nothing when none is left.
    void showRows(int16_t y, int16_t h);
    void fill(uint8_t color);
    // A point off the panel is ignored.
    void pixel(uint8_t x, uint8_t y, uint8_t color);
    // Grey level 0..15 of a pixel of the frame buffer, 0 off the panel.
    uint8_t pixel(uint8_t x, uint8_t y) const;
    void fillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t color);
    void line(uint8_t x1, uint8_t y1, uint8_t x2, uint8_t y2, uint8_t color);
    void scroll(int16_t dx, int16_t dy);
    void text(const char* str, int16_t x, uint8_t y, uint8_t color);
    void contrast(uint8_t contrast);
    void rotate(bool rotate);
    void invert(bool invert);
    // Load a custom grayscale table: the pulse widths of levels 1 to 15, in
    // increasing order (level 0 has none). linearLookup() restores the default.
    void lookup(const uint8_t table[15]);
    void linearLookup();
    void powerOff();
    void powerOn();

   private:
    uint8_t _width;
    uint8_t _height;
    uint8_t* _buffer;
    size_t _buffSize;

    uint8_t _colAddr[2];
    uint8_t _rowAddr[2];
    uint8_t _offset;

    void initDisplay();

   protected:
    virtual void writeCmd(uint8_t cmd) = 0;
    virtual void writeData(const uint8_t* data, size_t len) = 0;
};
