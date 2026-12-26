// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiSsd1327Backend.h"

#include <SteamiInternalSpi.h>

#include "SteamiRgb.h"

uint8_t SteamiSsd1327Backend::gray(uint16_t rgb565) {
    if (rgb565 != _lastColor) {
        _lastColor = rgb565;
        _lastGray = SteamiRgb::fromRgb565(rgb565).gray4();
    }
    return _lastGray;
}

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
