// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacRgbRing.h"

#include <string.h>

uint8_t JacdacLedService::packPixels(const uint8_t* data, uint8_t len, uint8_t* out) const {
    memcpy(out, data, len);
    return len;
}

uint16_t JacdacLedService::pixelsCommand() const {
    return JACDAC_SET | 0x02;
}

int JacdacLedService::numPixels() {
    uint8_t reply[2];
    uint8_t len = sizeof(reply);
    if (!get(0x182, reply, len) || len < 2) {
        return 0;
    }
    return reply[0] | reply[1] << 8;
}
