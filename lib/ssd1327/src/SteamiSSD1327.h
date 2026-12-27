// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <Wire.h>
#ifdef ARDUINO
#include <SPI.h>
#else
#include "SPI.h"
#endif

#include "SteamiSSD1327Core.h"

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
};
#endif

class WS_OLED_128X128_I2C : public SSD1327_I2C {
   public:
    WS_OLED_128X128_I2C(TwoWire& wire = Wire, uint8_t address = 0x3C)
        : SSD1327_I2C(128, 128, wire, address) {}
};
