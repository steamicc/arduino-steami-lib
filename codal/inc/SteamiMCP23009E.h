// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiMCP23009ECore.h"

// CODAL class of the MCP23009E: the methods of SteamiMCP23009ECore.h, the same as on Arduino. Call
// them from a fiber, after steami.init(), with the pin steami.io.resetExpander.
//
// Call poll() often: it runs the callbacks of interruptOnChange() and the like, in its own fiber.
// The interrupt output of the chip is not used: on the board, it shares its EXTI line with the MENU
// button. The chip keeps the first change, so a short tap between two poll() is not lost.
class SteamiMCP23009E : public SteamiMCP23009ECore {
   public:
    SteamiMCP23009E(codal::STM32I2C& i2c, codal::STM32Pin& resetPin,
                    uint8_t address = MCP23009_I2C_ADDR)
        : SteamiMCP23009ECore(i2c, &resetPin, address) {}

    bool begin() { return beginChip(); }
};
