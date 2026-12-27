// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiSSD1327.h"

#ifdef ARDUINO
#include <SPI.h>
#include <SteamiInternalSpi.h>
#endif

SSD1327_I2C::SSD1327_I2C(uint8_t width, uint8_t height, TwoWire& wire, uint8_t address)
    : SSD1327(width, height), _wire(&wire), _address(address) {}

void SSD1327_I2C::writeCmd(uint8_t cmd) {
    _cmdArr[1] = cmd;
    _wire->beginTransmission(_address);
    _wire->write(_cmdArr, 2);
    _wire->endTransmission();
}

void SSD1327_I2C::writeData(const uint8_t* data, size_t len) {
    const size_t chunkSize = 31;
    size_t offset = 0;

    while (offset < len) {
        size_t toSend = len - offset;
        if (toSend > chunkSize)
            toSend = chunkSize;

        _wire->beginTransmission(_address);
        _wire->write(REG_DATA);
        _wire->write(data + offset, toSend);
        _wire->endTransmission();

        offset += toSend;
    }
}

SSD1327_SPI::SSD1327_SPI(uint8_t width, uint8_t height, SPIClass& spi, uint8_t dc, uint8_t res,
                         uint8_t cs)
    : SSD1327(width, height), _spi(&spi), _dc(dc), _res(res), _cs(cs) {
    _rate = 10000000;
    pinMode(_dc, OUTPUT);
    digitalWrite(_dc, LOW);
    if (_res != 255) {
        pinMode(_res, OUTPUT);
        digitalWrite(_res, HIGH);
        reset();
    }
    pinMode(_cs, OUTPUT);
    digitalWrite(_cs, HIGH);
}

void SSD1327_SPI::reset() {
    if (_res == 255)
        return;
    digitalWrite(_res, LOW);
    delayMicroseconds(500);
    digitalWrite(_res, HIGH);
}
void SSD1327_SPI::writeCmd(uint8_t cmd) {
    _spi->beginTransaction(SPISettings(_rate, MSBFIRST, SPI_MODE0));
    pinMode(_dc, OUTPUT);
    digitalWrite(_cs, HIGH);
    digitalWrite(_dc, LOW);
    digitalWrite(_cs, LOW);
    _spi->transfer(cmd);
    digitalWrite(_cs, HIGH);
    _spi->endTransaction();
}

void SSD1327_SPI::writeData(const uint8_t* data, size_t len) {
    _spi->beginTransaction(SPISettings(_rate, MSBFIRST, SPI_MODE0));

    pinMode(_dc, OUTPUT);
    digitalWrite(_cs, HIGH);
    digitalWrite(_dc, HIGH);
    digitalWrite(_cs, LOW);

    for (size_t i = 0; i < len; i++) {
        _spi->transfer(data[i]);
    }

    digitalWrite(_cs, HIGH);
    _spi->endTransaction();
}

#ifdef ARDUINO
SteamiSSD1327::SteamiSSD1327()
    : SSD1327_SPI(128, 128, steamiInternalSpi(), SPI_INT_MISO, RST_DISPLAY, CS_DISPLAY) {}

bool SteamiSSD1327::begin() {
    steamiInternalSpi().begin();
    return SSD1327::begin();
}
#endif
