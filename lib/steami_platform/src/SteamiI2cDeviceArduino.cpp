// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiI2cDevice.h"

#ifndef STEAMI_TARGET_CODAL

#include <Arduino.h>
#include <Wire.h>

bool SteamiI2cDevice::i2cSend(const uint8_t* data, size_t length, bool stop) {
    _bus->beginTransmission(_address);
    if (length > 0) {
        _bus->write(data, length);
    }
    return _bus->endTransmission(stop) == 0;
}

size_t SteamiI2cDevice::i2cReceive(uint8_t* data, size_t length) {
#if defined(STM32_CORE_VERSION_MAJOR) && (STM32_CORE_VERSION_MAJOR < 3)
    if (length > 255) {  // the length is on 8 bits before the version 3 of the core
        return 0;
    }
    const size_t got = _bus->requestFrom(_address, static_cast<uint8_t>(length));
#else
    const size_t got = _bus->requestFrom(_address, length);
#endif
    size_t n = 0;
    while (n < got && n < length && _bus->available()) {
        data[n++] = static_cast<uint8_t>(_bus->read());
    }
    return n;
}

#endif
