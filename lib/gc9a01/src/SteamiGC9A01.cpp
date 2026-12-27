// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiGC9A01.h"

#include <SteamiInternalSpi.h>
#include <SteamiPlatform.h>
#include <string.h>

GC9A01_SPI::GC9A01_SPI(SPIClass& spi, uint8_t dc, uint8_t rst, uint8_t cs)
    : _spi(&spi), _dc(dc), _rst(rst), _cs(cs) {}

void GC9A01_SPI::reset() {
    pinMode(_cs, OUTPUT);
    digitalWrite(_cs, HIGH);
    pinMode(_dc, OUTPUT);
    digitalWrite(_dc, HIGH);

    if (_rst == GC9A01_PIN_NONE) {
        writeCmd(GC9A01_CMD_SWRESET);
        delay(GC9A01_RESET_DELAY_MS);
        return;
    }
    pinMode(_rst, OUTPUT);
    digitalWrite(_rst, HIGH);
    delay(10);
    digitalWrite(_rst, LOW);
    delay(10);
    digitalWrite(_rst, HIGH);
    delay(GC9A01_RESET_DELAY_MS);
}

// 16 MHz is the SPI1 maximum on the STeaMi (PCLK2 = 32 MHz, smallest
// prescaler /2). The core uses the fastest clock it can derive from the bus
// clock without exceeding _rate.
void GC9A01_SPI::beginWrite(bool data) {
    _spi->beginTransaction(SPISettings(_rate, MSBFIRST, SPI_MODE0));
    // On the STeaMi D/C is the internal SPI MISO pin: beginTransaction()
    // hands it to the SPI peripheral, take it back as a GPIO.
    pinMode(_dc, OUTPUT);
    digitalWrite(_cs, HIGH);
    digitalWrite(_dc, data ? HIGH : LOW);
    digitalWrite(_cs, LOW);
}

void GC9A01_SPI::endWrite() {
    digitalWrite(_cs, HIGH);
    _spi->endTransaction();
}

void GC9A01_SPI::writeCmd(uint8_t cmd) {
    beginWrite(false);
    _spi->transfer(cmd);
    endWrite();
}

#if defined(STEAMI_TARGET_STM32) && defined(SPI_SR_FTLVL)
// Sends 8-bit frames without reading the answers. A 16-bit write puts two
// frames in the FIFO, the low byte first: the order of the buffer.
static void transmitOnly(SPI_TypeDef* spi, const uint8_t* data, size_t len) {
    while (len >= 2) {
        while ((spi->SR & SPI_SR_TXE) == 0) {
        }
        uint16_t pair;
        memcpy(&pair, data, sizeof(pair));
        *reinterpret_cast<volatile uint16_t*>(&spi->DR) = pair;
        data += 2;
        len -= 2;
    }
    if (len != 0) {
        while ((spi->SR & SPI_SR_TXE) == 0) {
        }
        *reinterpret_cast<volatile uint8_t*>(&spi->DR) = *data;
    }
    while ((spi->SR & (SPI_SR_FTLVL | SPI_SR_BSY)) != 0) {
    }
    // The answers overran the receive FIFO: empty it and clear the overrun
    // (DR then SR), or the next transfer() would read an old byte.
    while ((spi->SR & SPI_SR_RXNE) != 0) {
        (void)*reinterpret_cast<volatile uint8_t*>(&spi->DR);
    }
    (void)spi->DR;
    (void)spi->SR;
}
#endif

void GC9A01_SPI::writeData(const uint8_t* data, size_t len) {
    if (data == nullptr || len == 0) {
        return;
    }
    beginWrite(true);
#if defined(STEAMI_TARGET_STM32) && defined(SPI_SR_FTLVL)
    // The transfer() of the core waits for each byte to come back before it
    // sends the next one: 216 ms for an image. Here the FIFO never runs empty
    // and the received bytes are dropped: close to the time on the wire, 58 ms.
    transmitOnly(_spi->getHandle()->Instance, data, len);
#elif defined(SPI_TRANSMITONLY)
    // STM32 core: transmit-only block transfers straight from the caller's
    // buffer (nothing is written back). The core takes a 16-bit length.
    const size_t maxChunk = 32768;
    while (len > 0) {
        const size_t n = len < maxChunk ? len : maxChunk;
        _spi->transfer(const_cast<uint8_t*>(data), n, SPI_TRANSMITONLY);
        data += n;
        len -= n;
    }
#else
    // Generic cores: transfer(buf, n) overwrites buf with the received
    // bytes, so send a copy.
    uint8_t chunk[64];
    while (len > 0) {
        const size_t n = len < sizeof(chunk) ? len : sizeof(chunk);
        memcpy(chunk, data, n);
        _spi->transfer(chunk, n);
        data += n;
        len -= n;
    }
#endif
    endWrite();
}

#ifdef ARDUINO
SteamiGC9A01::SteamiGC9A01()
    : GC9A01_SPI(steamiInternalSpi(), SPI_INT_MISO, RST_DISPLAY, CS_DISPLAY) {}

bool SteamiGC9A01::begin() {
    steamiInternalSpi().begin();
    return GC9A01_SPI::begin();
}
#endif
