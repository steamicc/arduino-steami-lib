// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacRgbStrip.h"

#include <string.h>

namespace {
constexpr uint16_t REG_NUM_PIXELS = 0x81;
constexpr uint16_t CMD_RUN = 0x81;
}  // namespace

bool JacdacLedStripService::setPixels(const uint8_t* data, uint8_t len) {
    // The light program: setall with one colour per pixel, then show without a wait.
    uint8_t program[3 + 3 * JACDAC_STRIP_MAX_PIXELS + 2] = {0xD0, 0xC0,
                                                            static_cast<uint8_t>(len / 3)};
    if (len > 3 * JACDAC_STRIP_MAX_PIXELS) {
        return false;
    }
    memcpy(program + 3, data, len);
    program[3 + len] = 0xD5;
    program[4 + len] = 0x00;
    return ackedCommand(CMD_RUN, program, static_cast<uint8_t>(len + 5));
}

int JacdacLedStripService::numPixels() {
    uint8_t reply[2];
    uint8_t len = sizeof(reply);
    if (!get(REG_NUM_PIXELS, reply, len) || len < 2) {
        return 0;
    }
    return reply[0] | reply[1] << 8;
}

bool JacdacLedStripService::setNumPixels(uint16_t count) {
    const uint8_t payload[2] = {static_cast<uint8_t>(count & 0xFF),
                                static_cast<uint8_t>(count >> 8)};
    return set(REG_NUM_PIXELS, payload, sizeof(payload));
}

bool JacdacRgbStrip::configure() {
    if (_length != 0) {
        const int wanted =
            _length < 1 ? 1
                        : (_length > JACDAC_STRIP_MAX_PIXELS ? JACDAC_STRIP_MAX_PIXELS : _length);
        const int known = _strip.numPixels();
        if (known != 0 && known != wanted && !_strip.setNumPixels(static_cast<uint16_t>(wanted))) {
            return false;  // not acknowledged: no image on a strip of another length
        }
    }
    return JacdacPixels::configure();
}
