// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <Wire.h>
#ifdef ARDUINO
#include <SPI.h>
#else
#include "SPI.h"
#endif

#include "SteamiSSD1327_const.h"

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

class SSD1327_I2C : public SSD1327 {
   public:
    SSD1327_I2C(uint8_t width, uint8_t height, TwoWire& wire = Wire, uint8_t address = 0x3C);

   private:
    TwoWire* _wire;
    uint8_t _address;
    uint8_t _cmdArr[2] = {REG_CMD, 0};
    uint8_t _dataList[2] = {REG_DATA, 0};

    void writeCmd(uint8_t cmd) override;
    void writeData(const uint8_t* data, size_t len) override;
};

class SSD1327_SPI : public SSD1327 {
   public:
    SSD1327_SPI(uint8_t width, uint8_t height, SPIClass& spi, uint8_t dc, uint8_t res, uint8_t cs);

   private:
    SPIClass* _spi;
    uint8_t _dc;
    uint8_t _res;
    uint8_t _cs;
    uint32_t _rate;

    void reset();
    void writeCmd(uint8_t cmd) override;
    void writeData(const uint8_t* data, size_t len) override;
};

class WS_OLED_128X128_SPI : public SSD1327_SPI {
   public:
    WS_OLED_128X128_SPI(SPIClass& spi, uint8_t dc, uint8_t res, uint8_t cs)
        : SSD1327_SPI(128, 128, spi, dc, res, cs) {}
};

#ifdef ARDUINO
class SteamiSSD1327 : public SSD1327_SPI {
   public:
    SteamiSSD1327();
    bool begin();

   private:
    static SPIClass& internalSpi();
};
#endif

class WS_OLED_128X128_I2C : public SSD1327_I2C {
   public:
    WS_OLED_128X128_I2C(TwoWire& wire = Wire, uint8_t address = 0x3C)
        : SSD1327_I2C(128, 128, wire, address) {}
};
