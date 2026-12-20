// SPDX-License-Identifier: GPL-3.0-or-later
// Synthesizes the runs of a Jacdac frame on the line, for the tests of the physical check.
#pragma once

#include <math.h>
#include <stdint.h>

#include <vector>

#include "../../jacdac_emulator/LineRuns.h"

// All durations in microseconds. A negative endPulse means no end pulse.
struct LineTiming {
    double startPulse = 11, startGap = 60, byteGap = 0, endGap = 0, endPulse = 12, idleBefore = 300;
};

// Idle high, start pulse, gap, 8N1 bytes at 1 us per bit with byteGap between them, endGap, end
// pulse, then 300 us high. Durations are rounded to the nearest tick.
inline std::vector<Run> synthFrame(const std::vector<uint8_t>& bytes, const LineTiming& t) {
    std::vector<Run> runs;
    auto put = [&runs](uint8_t level, double us) {
        uint32_t ticks = static_cast<uint32_t>(lround(us * SAMPLES_PER_US));
        if (ticks == 0) {
            return;
        }
        if (!runs.empty() && runs.back().level == level) {
            runs.back().ticks += ticks;
        } else {
            runs.push_back(Run{level, ticks});
        }
    };
    put(1, t.idleBefore);
    put(0, t.startPulse);
    put(1, t.startGap);
    for (size_t i = 0; i < bytes.size(); ++i) {
        if (i > 0) {
            put(1, t.byteGap);
        }
        put(0, 1);  // start bit
        for (int bit = 0; bit < 8; ++bit) {
            put((bytes[i] >> bit) & 1 ? 1 : 0, 1);
        }
        put(1, 1);  // stop bit
    }
    put(1, t.endGap);
    if (t.endPulse >= 0) {
        put(0, t.endPulse);
    }
    put(1, 300);
    return runs;
}
