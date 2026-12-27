// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiDisplaySpi.h"
#include "SteamiGC9A01Core.h"

// CODAL class of the GC9A01, the display of the STeaMi V1c: the methods of GC9A01 in
// SteamiGC9A01Core.h, the same as on Arduino. Call them from a fiber, after steami.init():
//
//   SteamiGC9A01 display(steami.spiInt, steami.io.misoDisplay, steami.io.resetDisplay,
//                        steami.io.csDisplay);
//
// begin() takes 115 200 bytes for the image, more than half of the RAM. Call it early: when they
// are not free in one block, CODAL stops the program (panic) and begin() does not return false.
//
// show() sends the whole image before it returns: the other fibers do not run meanwhile.
class SteamiGC9A01 : public GC9A01 {
   public:
    SteamiGC9A01(codal::STM32SPI& spi, codal::STM32Pin& dc, codal::STM32Pin& rst,
                 codal::STM32Pin& cs)
        : _wire(spi, dc, rst, cs, 16000000) {}

   protected:
    void reset() override { _wire.reset(GC9A01_RESET_DELAY_MS); }
    void writeCmd(uint8_t cmd) override { _wire.send(false, &cmd, 1); }
    void writeData(const uint8_t* data, size_t len) override { _wire.send(true, data, len); }

   private:
    SteamiDisplaySpi _wire;
};
