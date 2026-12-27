// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiIMP34DT05.h"

#include <CodalComponent.h>

#include "SteamiEvents.h"

using codal::Event;

// The microphone has no address. This one is not on 7 bits, so no chip has it. Not 0, which means
// "any value" on the message bus.
static constexpr uint8_t TICK = 0x80;

SteamiIMP34DT05::SteamiIMP34DT05() : SteamiSampler(TICK) {}

void SteamiIMP34DT05::measure() {
    if (!isAlive()) {
        return;
    }
    const LevelResult level = windowLevel(false);
    if (isnan(level.rms)) {
        return;  // no window yet
    }
    _last = level;
    Event(DEVICE_ID_SYSTEM_MICROPHONE, STEAMI_EVT_DATA_UPDATE);
}

// The stack of CODAL is 2 KB. No fiber sleeps while it uses this memory, so they can share it. It
// is only in the programs that ask for a frequency.
SteamiIMP34DT05Core::FftWork& SteamiIMP34DT05::work() {
    static FftWork memory;
    return memory;
}

float SteamiIMP34DT05::dominantFrequencyHz() {
    return SteamiIMP34DT05Core::dominantFrequencyHz(work());
}

float SteamiIMP34DT05::dominantFrequencyAbove(float minDbSpl) {
    return SteamiIMP34DT05Core::dominantFrequencyHz(work(), minDbSpl);
}

float SteamiIMP34DT05::computeDominantFrequency(const int16_t* samples, size_t count,
                                                float sampleRateHz) {
    return SteamiIMP34DT05Core::computeDominantFrequency(samples, count, sampleRateHz, work());
}
