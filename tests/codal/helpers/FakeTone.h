// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Event.h>
#include <SteamiPdmSai.h>
#include <math.h>

#include "FakePdmSource.h"

// A tone as the microphone gives it, in slot 0: a sigma-delta modulator of the second order. One
// block each millisecond, as the interrupt of the DMA.
struct Tone {
    double amplitude = 0.1;  // of the full scale
    double frequency = 1000;
    bool flat = false;    // a data line that nothing drives
    bool silent = false;  // the DMA does not send anything

    void onMillisecond(codal::Event) {
        uint8_t block[IMP34DT05_SAI_BYTES_PER_BLOCK] = {};
        for (int i = 0; !flat && i < IMP34DT05_PDM_BYTES_PER_BLOCK * 8; i++) {
            const double x = amplitude * sin(2 * M_PI * frequency * bit++ / IMP34DT05_PDM_CLOCK_HZ);
            first += x - feedback;
            second += first - feedback;
            feedback = second >= 0 ? 1 : -1;
            if (second >= 0) {
                block[i / 8 * IMP34DT05_SAI_SLOTS] |= static_cast<uint8_t>(0x80 >> (i % 8));
            }
        }
        if (!silent) {
            fakePdmSource().feed(block, sizeof(block));
        }
    }

   private:
    double first = 0, second = 0, feedback = 0;
    uint32_t bit = 0;
};
