// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiIMP34DT05.h"

float SteamiIMP34DT05::dominantFrequencyHz() {
    FftWork work;
    return SteamiIMP34DT05Core::dominantFrequencyHz(work);
}

float SteamiIMP34DT05::dominantFrequencyAbove(float minDbSpl) {
    FftWork work;
    return SteamiIMP34DT05Core::dominantFrequencyHz(work, minDbSpl);
}

float SteamiIMP34DT05::computeDominantFrequency(const int16_t* samples, size_t count,
                                                float sampleRateHz) {
    FftWork work;
    return SteamiIMP34DT05Core::computeDominantFrequency(samples, count, sampleRateHz, work);
}
