// SPDX-License-Identifier: GPL-3.0-or-later

#include <SteamiDisplaySpi.h>
#include <SteamiTime.h>

void SteamiDisplaySpi::reset(uint32_t readyMs) {
    _cs.setDigitalValue(1);
    // Another user of the bus may have given this pin to the SPI as its MISO, unknown to the pin:
    // disconnect() makes the next write configure it again.
    _spi.disableMISO();
    _dc.disconnect();
    _dc.setDigitalValue(1);

    _rst.setDigitalValue(1);
    steamiSleepMs(10);
    _rst.setDigitalValue(0);
    steamiSleepMs(10);
    _rst.setDigitalValue(1);
    steamiSleepMs(readyMs);
}

void SteamiDisplaySpi::send(bool isData, const uint8_t* data, size_t length) {
    if (data == nullptr || length == 0) {
        return;
    }
    _dc.setDigitalValue(isData ? 1 : 0);
    steamiSpiSend(_spi, _cs, _frequency, data, length);
}
