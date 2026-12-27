// SPDX-License-Identifier: GPL-3.0-or-later

// The wire of the displays under CODAL: SPI in mode 0, and the D/C, reset and CS pins. Internal to
// the library: a program uses SteamiGC9A01 or SteamiSSD1327.

#pragma once

#include <STM32Pin.h>
#include <STM32SPI.h>
#include <stddef.h>
#include <stdint.h>

/// Bytes of one transaction without STM32SPI::transfer(data, length): it keeps two copies of them.
constexpr size_t STEAMI_SPI_CHUNK = 256;

/// The fastest clock without it: the pins of these versions of codal-stm32 have slow edges.
constexpr uint32_t STEAMI_SPI_SLOW_HZ = 8000000;

/// Sends the bytes, with CS low. With an STM32SPI that has transfer(data, length), in one block and
/// without a copy. With an older one, in chunks, slower.
///
/// CS goes up after each chunk: SCK is released between two transactions, and its edge would count
/// as one more bit. The displays go on with the next byte.
template <class Spi, class Pin>
void steamiSpiSend(Spi& spi, Pin& cs, uint32_t frequency, const uint8_t* data, size_t length) {
    constexpr bool hasTransfer = requires { spi.transfer(data, static_cast<uint32_t>(length)); };

    spi.disableMISO();  // this pin is the D/C of the display
    spi.setMode(0);
    if constexpr (hasTransfer) {
        spi.setFrequency(frequency);
        spi.beginTransaction();
        cs.setDigitalValue(0);
        spi.transfer(data, static_cast<uint32_t>(length));
        cs.setDigitalValue(1);
        spi.endTransaction();
    } else {
        spi.setFrequency(frequency < STEAMI_SPI_SLOW_HZ ? frequency : STEAMI_SPI_SLOW_HZ);
        while (length > 0) {
            const size_t count = length < STEAMI_SPI_CHUNK ? length : STEAMI_SPI_CHUNK;
            spi.beginTransaction();
            for (size_t i = 0; i < count; i++) {
                spi.writeTransaction(data[i]);
            }
            cs.setDigitalValue(0);
            spi.endTransaction();  // sends them
            cs.setDigitalValue(1);
            data += count;
            length -= count;
        }
    }
}

class SteamiDisplaySpi {
   public:
    SteamiDisplaySpi(codal::STM32SPI& spi, codal::STM32Pin& dc, codal::STM32Pin& rst,
                     codal::STM32Pin& cs, uint32_t frequency)
        : _spi(spi), _dc(dc), _rst(rst), _cs(cs), _frequency(frequency) {}

    /// Takes the pins, then resets the display and waits `readyMs` for it.
    void reset(uint32_t readyMs);

    /// Sends bytes, as a command or as data. The other fibers do not run meanwhile.
    void send(bool isData, const uint8_t* data, size_t length);

   private:
    codal::STM32SPI& _spi;
    codal::STM32Pin& _dc;
    codal::STM32Pin& _rst;
    codal::STM32Pin& _cs;
    uint32_t _frequency;
};
