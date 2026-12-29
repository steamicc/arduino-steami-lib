// SPDX-License-Identifier: GPL-3.0-or-later
// RGB Strip of the KittenBot Jacdac kit B. The methods of the RGB Ring, on a strip driven by small
// light programs. The LED current cap is shared with the rings. A strip that restarted gets its
// image again as the ring does, by the same light program, after its length if the object had to
// write it to that module.
#pragma once

#include "JacdacPixels.h"

constexpr uint8_t JACDAC_STRIP_MAX_PIXELS = 75;  // a whole strip in one frame: a second one
                                                 // could overwrite the first

class JacdacLedStripService : public JacdacPixelService {
   public:
    JacdacLedStripService() : JacdacPixelService(0x126F00E0) {}
    uint8_t packPixels(const uint8_t* data, uint8_t len, uint8_t* out) const override;
    uint16_t pixelsCommand() const override;
    int numPixels() override;
    bool setNumPixels(uint16_t count);
};

class JacdacRgbStrip : public JacdacPixels {
   public:
    /// `length` is the number of LEDs of the strip (1 to 75). 0: the length the module knows.
    explicit JacdacRgbStrip(int number = 0, int length = 0)
        : JacdacPixels("RGB strip", "JacdacRgbStrip", _list, number, _strip, _colours,
                       JACDAC_STRIP_MAX_PIXELS),
          _length(length) {}

   protected:
    bool configureFirst() override;
    bool needsPower() const override { return true; }

   private:
    JacdacLedStripService _strip;
    JacdacService* _list[1] = {&_strip};
    // Drawn, then the light program that showed the last image.
    uint8_t _colours[2 * 3 * JACDAC_STRIP_MAX_PIXELS + JACDAC_PIXELS_PAYLOAD_EXTRA] = {};
    int _length;
    uint8_t _lengthPayload[2] = {};  // the length, as the background writes it again
};
