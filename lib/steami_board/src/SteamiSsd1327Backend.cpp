// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiSsd1327Backend.h"

#include <SteamiInternalSpi.h>

#ifdef ARDUINO

SteamiSsd1327Backend::SteamiSsd1327Backend() = default;

bool SteamiSsd1327Backend::begin() {
    return _oled.begin();  // SteamiSSD1327 begins its SPI bus first
}

#else

SteamiSsd1327Backend::SteamiSsd1327Backend()
    : _oled(128, 128, steamiInternalSpi(), SPI_INT_MISO, RST_DISPLAY, CS_DISPLAY) {}

bool SteamiSsd1327Backend::begin() {
    steamiInternalSpi().begin();
    return _oled.begin();
}

#endif
