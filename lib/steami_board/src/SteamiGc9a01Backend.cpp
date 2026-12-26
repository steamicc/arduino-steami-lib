// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiGc9a01Backend.h"

#include <SteamiInternalSpi.h>

#ifdef ARDUINO

SteamiGc9a01Backend::SteamiGc9a01Backend() = default;

bool SteamiGc9a01Backend::begin() {
    return _tft.begin();  // SteamiGC9A01 begins its SPI bus first
}

#else

SteamiGc9a01Backend::SteamiGc9a01Backend()
    : _tft(steamiInternalSpi(), SPI_INT_MISO, RST_DISPLAY, CS_DISPLAY) {}

bool SteamiGc9a01Backend::begin() {
    steamiInternalSpi().begin();
    return _tft.begin();
}

#endif
