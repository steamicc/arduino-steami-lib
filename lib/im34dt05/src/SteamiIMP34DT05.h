// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>

#include "SteamiIMP34DT05Core.h"

// Arduino class of the IMP34DT05: see SteamiIMP34DT05Core.h for the other methods.
class SteamiIMP34DT05 : public SteamiIMP34DT05Core {
   public:
    // --- Frequency -------------------------------------------------------

    // Record IMP34DT05_FFT_SIZE samples (32 ms) and return the frequency
    // of the strongest component, in Hz (about 1 Hz resolution after
    // interpolation). Blocks about 35 ms; clears the samples waiting for
    // read(). NAN when not running or on silence. Takes 4 KB of stack.
    float dominantFrequencyHz();

    // Frequency of the strongest component of `count` samples taken at
    // `sampleRateHz`: Hann window, radix-2 FFT, Gaussian interpolation
    // of the peak. `count` must be a power of two from 16 to
    // IMP34DT05_FFT_MAX_SIZE. NAN on a bad size or on silence. Takes 4 KB
    // of stack.
    static float computeDominantFrequency(const int16_t* samples, size_t count, float sampleRateHz);

   private:
    // For frequency() of SteamiMicrophone: NAN too when the record is below minDbSpl.
    friend class SteamiMicrophone;
    float dominantFrequencyAbove(float minDbSpl);
};
