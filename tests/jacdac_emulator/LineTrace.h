// SPDX-License-Identifier: GPL-3.0-or-later
// The last runs of the Jacdac line and what the decoder made of them, kept to explain a frame that
// ends without a verdict (https://github.com/steamicc/arduino-steami-lib/issues/579) or is dropped
// (https://github.com/steamicc/arduino-steami-lib/issues/832). It only
// watches: no measure and no verdict depends on it. No Arduino header: it builds in the native
// env.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "LineRuns.h"

class Json;

class LineTrace {
   public:
    static const uint32_t RUNS = 1024;   // runs kept, a power of two
    static const uint32_t EVENTS = 32;   // decoder events kept, a power of two
    static const uint32_t BEFORE = 256;  // runs of a capture before the frame came...
    static const uint32_t AFTER = 64;    // ...and after it
    static const size_t CAPTURES = 2;    // the first ones are kept, the next ones are counted

    enum class Event : uint8_t {
        Start,      // a start pulse taken; value: its ticks
        Ignored,    // a long low run without the idle time before it; value: the high ticks before
        Abandoned,  // a second long low run too soon after a start pulse; value: the gap in ticks
        Shape,      // a shape given out; value: its bytes
        Sent        // the emulator has a frame to send, once the line is free; value: its bytes
    };

    // Called by the decoder, in this header so that it links without the JSON part. No allocation.
    void run(const Run& r) {
        runs_[count_++ % RUNS] = r;
        clock_ += r.ticks;
    }
    // `tick`: on the clock of the runs, from the last clear().
    void event(Event what, uint64_t tick, uint32_t value) {
        events_[eventCount_++ % EVENTS] = {what, static_cast<uint32_t>(tick), value};
    }
    void state(bool inFrame, uint8_t openLevel, uint32_t openTicks) {
        inFrame_ = inFrame;
        openLevel_ = openLevel;
        openTicks_ = openTicks;
    }
    // Forgets the runs and the events, not the captures.
    void clear() {
        count_ = 0;
        clock_ = 0;
        eventCount_ = 0;
        state(false, 0, 0);
    }

    // The end of what was read of the line, the run in progress included.
    uint32_t now() const { return clock_ + openTicks_; }
    // The number of runs seen so far, to be given to capture() later.
    uint32_t position() const { return count_; }
    // Keeps the runs around `position` and the events from the first of these runs on.
    // `why` is a literal: it is not copied.
    void capture(const char* why, const std::vector<uint8_t>& frame, uint32_t position);
    void clearCaptures();
    void write(Json& out) const;

   private:
    struct Mark {
        Event what;
        uint32_t tick;
        uint32_t value;
    };
    struct Capture {
        const char* why = "";
        std::vector<uint8_t> frame;
        uint32_t startTick = 0;  // of the first run
        uint32_t heldTick = 0;   // the end of the last run when the frame came
        uint32_t endTick = 0;    // the end of the last run when the capture was made
        bool inFrame = false;
        Run open = {0, 0};
        std::vector<Run> runs;
        std::vector<Mark> events;
    };

    Run runs_[RUNS] = {};
    uint32_t count_ = 0;
    uint32_t clock_ = 0;  // ticks at the end of the last run; wraps after 17 minutes
    Mark events_[EVENTS] = {};
    uint32_t eventCount_ = 0;
    bool inFrame_ = false;
    uint8_t openLevel_ = 0;
    uint32_t openTicks_ = 0;
    std::vector<Capture> captures_;
    uint32_t missed_ = 0;
};
