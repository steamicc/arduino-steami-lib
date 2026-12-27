// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiI2cDevice.h"

#include <string.h>

bool SteamiI2cDevice::i2cWrite(uint8_t reg, const uint8_t* data, size_t length) {
    uint8_t frame[1 + 8];
    if (length > sizeof(frame) - 1) {
        return false;
    }
    frame[0] = reg;
    memcpy(&frame[1], data, length);
    return i2cSend(frame, 1 + length);
}

bool SteamiI2cDevice::i2cRead(uint8_t reg, uint8_t* data, size_t length) {
    if (i2cSend(&reg, 1, false) && i2cReceive(data, length) == length) {
        return true;
    }
    memset(data, 0, length);
    return false;
}
