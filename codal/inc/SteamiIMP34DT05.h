// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <math.h>

#include "SteamiIMP34DT05Core.h"
#include "SteamiSampler.h"

// CODAL class of the microphone: the methods of SteamiIMP34DT05Core.h, the same as on Arduino, plus
// events. Call them from a fiber, after steami.init(). One object per program.
//
// With startEvents(), DEVICE_ID_SYSTEM_MICROPHONE, value STEAMI_EVT_DATA_UPDATE, tells at each
// period that last() has the sound level of the last completed window. Take a period of
// levelWindowMs() or more: a shorter one gives the same window twice.
//
// The driver owns SAI1, PLLSAI1 and DMA1 channel 1: do not use STM32SAI nor MP34DT01 of codal-stm32
// in the same program. The callback of onReceive() runs in the interrupt: no event listener is
// called there, and it must not sleep.
class SteamiIMP34DT05 : public SteamiIMP34DT05Core, public SteamiSampler {
   public:
    SteamiIMP34DT05();

    // The level of the last event. NAN before the first one. A microphone that is stopped changes
    // nothing and sends no event.
    const LevelResult& last() const { return _last; }

    // Record IMP34DT05_FFT_SIZE samples (32 ms) and return the frequency of the strongest
    // component, in Hz. The other fibers run during the recording. NAN when not running or on
    // silence. One fiber at a time: they would share the samples.
    float dominantFrequencyHz();

    // The same for `count` samples taken at `sampleRateHz`: a power of two from 16 to
    // IMP34DT05_FFT_MAX_SIZE. NAN on a bad size or on silence. Never from an interrupt.
    static float computeDominantFrequency(const int16_t* samples, size_t count, float sampleRateHz);

   private:
    // For frequency() of SteamiMicrophone: NAN too when the record is below minDbSpl.
    friend class SteamiMicrophone;
    float dominantFrequencyAbove(float minDbSpl);

    void measure() override;
    static FftWork& work();

    LevelResult _last = {NAN, 0, NAN, NAN};
};
