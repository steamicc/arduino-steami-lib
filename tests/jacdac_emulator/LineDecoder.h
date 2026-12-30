// SPDX-License-Identifier: GPL-3.0-or-later
// Measures the frames on the Jacdac line from its runs: start pulse, start gap, byte gaps, end gap
// and end pulse, plus the bytes. No Arduino header: it builds in the native env.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "LineRuns.h"
#include "LineTrace.h"

// What a shape keeps of a frame, so that a noisy line cannot grow it without bound: a Jacdac frame
// is at most 252 bytes; one frame of 256 bytes needs at most 2 runs per bit edge, 10 bits a byte.
// The measures and the verdict are not affected for the kept bytes.
constexpr size_t SHAPE_BYTES_MAX = 256;
constexpr size_t SHAPE_RUNS_MAX = SHAPE_BYTES_MAX * 10 * 2;

// All durations in ticks of the sampling clock.
struct FrameShape {
    uint32_t startPulse = 0, startGap = 0, maxByteGap = 0;
    bool hasEnd = false;
    uint32_t endGap = 0, endPulse = 0;
    bool hasFrameGap = false;
    uint32_t frameGap = 0;  // end of the previous frame's end pulse -> this start pulse
    std::vector<uint8_t> bytes;
    // From the start of the start pulse to the end of the end pulse (or of the last stop bit when
    // hasEnd is false).
    std::vector<Run> runs;
};

// A shape is emitted once its end pulse, or 200 us of high line after its last byte, has been
// seen. The state is carried across feed() calls, whatever the split of the runs.
// Every run fed is finished (a run is emitted at the next level change), so an end pulse closes
// its frame at its rising edge. `open` is the run still in progress on the line, if any
// (RunExtractor::openRun): it lets the time bounds (200 us after the last byte, 1 ms after a
// start pulse) and the bits of the last byte be judged before the next edge comes.
class LineDecoder {
   public:
    void feed(const Run* runs, size_t n, std::vector<FrameShape>& out, const Run* open = nullptr);
    void reset();
    // Tells `trace` the runs and the decisions from now on. Not owned.
    void attachTrace(LineTrace* trace) { trace_ = trace; }

   private:
    struct Item {
        uint8_t level;
        uint32_t ticks;
        uint64_t start;  // absolute tick
    };
    enum class State : uint8_t { Idle, Frame };

    void append(const Run& run);
    Item at(size_t k) const;  // buf_[k], or the open run at buf_.size()
    bool stepIdle();
    bool stepFrame(std::vector<FrameShape>& out);
    void emit(size_t endIdx, uint64_t endTick, uint64_t lastEndTick, std::vector<FrameShape>& out);
    void abandon(uint32_t gap);
    void goIdle(size_t at);
    void tell(LineTrace::Event what, uint64_t tick, uint32_t value) {
        if (trace_) {
            trace_->event(what, tick, value);
        }
    }

    size_t total() const { return buf_.size() + (openTicks_ > 0 ? 1 : 0); }

    std::vector<Item> buf_;  // merged runs; the last one may still grow
    uint64_t clock_ = 0;     // absolute tick at the end of buf_
    uint8_t openLevel_ = 0;  // the run in progress, from clock_ on, as of the last feed()
    uint32_t openTicks_ = 0;
    State state_ = State::Idle;
    size_t ri_ = 0;          // Idle: next run to examine
    uint8_t prevLevel_ = 0;  // the run before buf_[ri_]
    uint32_t prevTicks_ = 0;
    size_t frameIdx_ = 0;  // Frame: the start pulse
    size_t cur_ = 0;       // Frame: run holding cursor_
    uint64_t cursor_ = 0;  // Frame: end of the last stop bit (end of the start pulse at first)
    bool firstByte_ = true;
    FrameShape shape_;
    bool haveLastEnd_ = false;
    uint64_t lastEnd_ = 0;
    LineTrace* trace_ = nullptr;
};
