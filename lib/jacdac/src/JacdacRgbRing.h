// SPDX-License-Identifier: GPL-3.0-or-later
// RGB Ring of the KittenBot Jacdac kit A. Its methods are those of JacdacPixels.
#pragma once

#include "JacdacPixels.h"

constexpr uint8_t JACDAC_RING_MAX_PIXELS = 64;  // a ring announcing more uses the first 64

class JacdacLedService : public JacdacPixelService {
   public:
    JacdacLedService() : JacdacPixelService(0x1609D4F0) {}
    uint8_t packPixels(const uint8_t* data, uint8_t len, uint8_t* out) const override;
    uint16_t pixelsCommand() const override;
    int numPixels() override;
};

class JacdacRgbRing : public JacdacPixels {
   public:
    explicit JacdacRgbRing(int number = 0)
        : JacdacPixels("RGB ring", "JacdacRgbRing", _list, number, _led, _colours,
                       JACDAC_RING_MAX_PIXELS) {}

   private:
    JacdacLedService _led;
    JacdacService* _list[1] = {&_led};
    // Drawn, then shown.
    uint8_t _colours[2 * 3 * JACDAC_RING_MAX_PIXELS + JACDAC_PIXELS_PAYLOAD_EXTRA] = {};
};
