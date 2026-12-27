// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#ifdef ARDUINO
#include <SPI.h>
#else
#include "SPI.h"
#endif

#include "SteamiGC9A01Core.h"

class GC9A01_SPI : public GC9A01 {
   public:
    // rst may be GC9A01_PIN_NONE: a software reset is used instead.
    GC9A01_SPI(SPIClass& spi, uint8_t dc, uint8_t rst, uint8_t cs);

   protected:
    void reset() override;
    void writeCmd(uint8_t cmd) override;
    void writeData(const uint8_t* data, size_t len) override;

   private:
    SPIClass* _spi;
    uint8_t _dc;
    uint8_t _rst;
    uint8_t _cs;
    uint32_t _rate = 16000000;

    void beginWrite(bool data);
    void endWrite();
};

#ifdef ARDUINO
// Built-in display of the STeaMi V1c: internal SPI bus, D/C on the internal
// MISO pin, CS_DISPLAY and RST_DISPLAY. The backlight is always on.
class SteamiGC9A01 : public GC9A01_SPI {
   public:
    SteamiGC9A01();
    bool begin() override;
};
#endif
