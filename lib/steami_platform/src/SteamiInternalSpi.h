// SPDX-License-Identifier: GPL-3.0-or-later

// The internal SPI bus of the board, the one of the display: the only place that builds it.
// Internal to the library: a sketch uses Steami.spi(). The bus of the edge connector is SPI.

#pragma once

#include <Arduino.h>
#include <SPI.h>

/// The internal SPI bus, not begun: the driver of the display begins it. Its MISO pin is also the
/// D/C pin of the display, and begin() takes it back.
inline SPIClass& steamiInternalSpi() {
    static SPIClass spi(SPI_INT_MOSI, SPI_INT_MISO, SPI_INT_SCK);
    return spi;
}
