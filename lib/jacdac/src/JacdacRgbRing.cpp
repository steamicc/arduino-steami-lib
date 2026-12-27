// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacRgbRing.h"

bool JacdacLedService::setPixels(const uint8_t* data, uint8_t len) {
    return set(0x02, data, len);
}

int JacdacLedService::numPixels() {
    uint8_t reply[2];
    uint8_t len = sizeof(reply);
    if (!get(0x182, reply, len) || len < 2) {
        return 0;
    }
    return reply[0] | reply[1] << 8;
}
