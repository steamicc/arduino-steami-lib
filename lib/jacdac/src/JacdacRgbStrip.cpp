// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacRgbStrip.h"

#include <string.h>

namespace {
constexpr uint16_t REG_NUM_PIXELS = 0x81;
constexpr uint16_t CMD_RUN = 0x81;
}  // namespace

uint8_t JacdacLedStripService::packPixels(const uint8_t* data, uint8_t len, uint8_t* out) const {
    // The light program: setall with one colour per pixel, then show without a wait.
    static_assert(3 + 3 * JACDAC_STRIP_MAX_PIXELS + 2 <= JACDAC_MAX_SIZE - 4 &&
                      JACDAC_PIXELS_PAYLOAD_EXTRA == 5,
                  "the program of a whole strip fits in one frame");
    out[0] = 0xD0;
    out[1] = 0xC0;
    out[2] = static_cast<uint8_t>(len / 3);
    memcpy(out + 3, data, len);
    out[3 + len] = 0xD5;
    out[4 + len] = 0x00;
    return static_cast<uint8_t>(len + JACDAC_PIXELS_PAYLOAD_EXTRA);
}

uint16_t JacdacLedStripService::pixelsCommand() const {
    return CMD_RUN;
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

bool JacdacRgbStrip::configureFirst() {
    if (_length == 0) {
        return true;
    }
    const int wanted =
        _length < 1 ? 1 : (_length > JACDAC_STRIP_MAX_PIXELS ? JACDAC_STRIP_MAX_PIXELS : _length);
    const int known = _strip.numPixels();
    if (known == 0 || known == wanted) {
        return true;  // a module that has the length asked is never written it
    }
    // The module has another length: it is written, and from now on the background writes it
    // too, first. False: not acknowledged, no image on a strip of another length.
    _lengthPayload[0] = static_cast<uint8_t>(wanted);
    setFirstWrite({_lengthPayload, JACDAC_SET | REG_NUM_PIXELS, sizeof(_lengthPayload)});
    return _strip.setNumPixels(static_cast<uint16_t>(wanted));
}
