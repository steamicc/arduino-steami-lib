// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiDisplaySpi.h"
#include "SteamiSSD1327Core.h"

// CODAL class of the SSD1327, the display of the STeaMi V1a and V1b: the methods of SSD1327 in
// SteamiSSD1327Core.h, the same as on Arduino. Call them from a fiber, after steami.init():
//
//   SteamiSSD1327 display(steami.spiInt, steami.io.misoDisplay, steami.io.resetDisplay,
//                         steami.io.csDisplay);
//
// The constructor takes 8192 bytes for the image: a program for all the boards builds it on a V1a
// or a V1b only.
//
// show() sends the whole image before it returns: the other fibers do not run meanwhile.
class SteamiSSD1327 : public SSD1327 {
   public:
    SteamiSSD1327(codal::STM32SPI& spi, codal::STM32Pin& dc, codal::STM32Pin& rst,
                  codal::STM32Pin& cs)
        : SSD1327(128, 128), _wire(spi, dc, rst, cs, 10000000) {}

    /// Resets the display, then as SSD1327::begin().
    bool begin() {
        _wire.reset(10);
        return SSD1327::begin();
    }

   protected:
    void writeCmd(uint8_t cmd) override { _wire.send(false, &cmd, 1); }
    void writeData(const uint8_t* data, size_t len) override { _wire.send(true, data, len); }

   private:
    SteamiDisplaySpi _wire;
};
