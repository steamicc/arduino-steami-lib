// SPDX-License-Identifier: GPL-3.0-or-later
// Samples PB7 (the Jacdac line) at 4 MHz: TIM2 update requests DMA2 channel 1, which copies
// GPIOB->IDR into a ring. Board only: on the native build every call does nothing.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "LineRuns.h"

// One sampler per board (the timer, the DMA channel and their interrupt are single): every
// LineSampler object drives the same state.
class LineSampler {
   public:
    // Starts the timer and the DMA. False if the DMA cannot be set up.
    bool begin();
    void end();
    bool running() const;

    // Moves the runs found so far to `out`: first the queue of the half / full transfer
    // interrupts, then the samples from the last read position up to the DMA's write position.
    // `ex` is the extractor of the caller; it takes over the state of the sampler's own, so that
    // a run is never cut between the interrupt and the drain. The DMA interrupt is masked.
    size_t drain(RunExtractor& ex, std::vector<Run>& out);

    // Masks the DMA interrupt until the next drain(), which reads what the ring got meanwhile:
    // that drain() has to come before the ring (4 ms) is full. For the time of a send(): the
    // interrupt reads all the samples since the last drain(), long enough to stretch a frame.
    void hold();

    // Samples expected from the CPU cycle counter since begin() minus samples written (timer
    // requests the DMA did not serve, or ring overrun), at least 0.
    uint64_t lostSamples();
};
