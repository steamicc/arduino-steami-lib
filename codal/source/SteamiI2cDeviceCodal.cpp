// SPDX-License-Identifier: GPL-3.0-or-later

#include <STM32I2C.h>
#include <SteamiI2cDevice.h>

// CODAL has its addresses on 8 bits: this file is the only place that shifts them.

bool SteamiI2cDevice::i2cSend(const uint8_t* data, size_t length, bool stop) {
    // write() copies the bytes without changing them, but takes a pointer that is not const.
    return _bus->write(static_cast<uint16_t>(_address << 1), const_cast<uint8_t*>(data),
                       static_cast<int>(length), !stop) == DEVICE_OK;
}

size_t SteamiI2cDevice::i2cReceive(uint8_t* data, size_t length) {
    const int result =
        _bus->read(static_cast<uint16_t>(_address << 1), data, static_cast<int>(length), false);
    return result == DEVICE_OK ? length : 0;
}
