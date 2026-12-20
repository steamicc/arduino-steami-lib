// SPDX-License-Identifier: GPL-3.0-or-later
// Runs of equal level in the samples of the Jacdac line. No Arduino header: it builds in the
// native env.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <vector>

#include "PhysicalConst.h"

struct Run {
    uint8_t level;  // 0 or 1
    uint32_t ticks;
};

// A run is emitted when the level changes; the run in progress is carried across calls.
class RunExtractor {
   public:
    void feed(const uint8_t* samples, size_t n, std::vector<Run>& out);
    void reset();

    // The run in progress (not emitted yet): false when there is none. Its start is the end of
    // the last emitted run.
    bool openRun(Run& run) const {
        if (!open_) {
            return false;
        }
        run = Run{level_, ticks_};
        return true;
    }

    // Same, calling emit(Run) for each finished run: no allocation, usable in an interrupt.
    template <typename Emit>
    void feedEach(const uint8_t* samples, size_t n, Emit emit) {
        constexpr uint32_t WORD_LINE = 0x01010101U * LINE_BIT;
        if (n == 0) {
            return;
        }
        if (!open_) {
            open_ = true;
            level_ = (samples[0] & LINE_BIT) ? 1 : 0;
            ticks_ = 0;
        }
        size_t i = 0;
        while (i < n) {
            // Four samples at a time while they all keep the level of the run.
            const uint32_t want = level_ ? WORD_LINE : 0;
            while (n - i >= 4) {
                uint32_t w;
                memcpy(&w, samples + i, 4);
                if ((w & WORD_LINE) != want) {
                    break;
                }
                ticks_ += 4;
                i += 4;
            }
            if (i >= n) {
                break;
            }
            const uint8_t level = (samples[i] & LINE_BIT) ? 1 : 0;
            if (level == level_) {
                ++ticks_;
            } else {
                emit(Run{level_, ticks_});
                level_ = level;
                ticks_ = 1;
            }
            ++i;
        }
    }

   private:
    bool open_ = false;
    uint8_t level_ = 0;
    uint32_t ticks_ = 0;
};
