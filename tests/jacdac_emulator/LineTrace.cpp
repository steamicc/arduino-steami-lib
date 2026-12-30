// SPDX-License-Identifier: GPL-3.0-or-later
#include "LineTrace.h"

#include <algorithm>

#include "Json.h"

static const char* const EVENT_NAMES[] = {"start", "ignored", "abandoned", "shape", "sent"};

void LineTrace::clearCaptures() {
    captures_.clear();
    missed_ = 0;
}

void LineTrace::capture(const char* why, const std::vector<uint8_t>& frame, uint32_t position) {
    if (captures_.size() >= CAPTURES) {
        missed_++;
        return;
    }
    const uint32_t oldest = count_ > RUNS ? count_ - RUNS : 0;
    const uint32_t held = std::max(std::min(position, count_), oldest);
    const uint32_t from = std::max(held > BEFORE ? held - BEFORE : 0, oldest);
    const uint32_t to = std::min(held + AFTER, count_);

    Capture c;
    c.why = why;
    c.frame = frame;
    c.endTick = clock_;
    c.inFrame = inFrame_;
    c.open = {openLevel_, openTicks_};
    // The clock is known at the last run only: walk back to the first one kept.
    uint32_t tick = clock_;
    c.heldTick = clock_;
    for (uint32_t i = count_; i > from; --i) {
        tick -= runs_[(i - 1) % RUNS].ticks;
        if (i - 1 == held) {
            c.heldTick = tick;
        }
    }
    c.startTick = tick;
    c.runs.reserve(to - from);
    for (uint32_t i = from; i < to; ++i) {
        c.runs.push_back(runs_[i % RUNS]);
    }
    for (uint32_t i = eventCount_ > EVENTS ? eventCount_ - EVENTS : 0; i < eventCount_; ++i) {
        const Mark& m = events_[i % EVENTS];
        if (static_cast<int32_t>(m.tick - c.startTick) >= 0) {
            c.events.push_back(m);
        }
    }
    captures_.push_back(std::move(c));
}

// Every tick is counted from the start of the first run of the capture.
void LineTrace::write(Json& out) const {
    out.beginObject();
    out.key("missed").integer(missed_);
    out.key("captures").beginArray();
    for (const Capture& c : captures_) {
        out.beginObject();
        out.key("why").str(c.why);
        out.key("frame").hex(c.frame);
        out.key("held_tick").integer(c.heldTick - c.startTick);
        out.key("end_tick").integer(c.endTick - c.startTick);
        out.key("in_frame").boolean(c.inFrame);
        auto signedTicks = [](const Run& r) {
            return r.level ? static_cast<int64_t>(r.ticks) : -static_cast<int64_t>(r.ticks);
        };
        out.key("open").integer(signedTicks(c.open));
        out.key("events").beginArray();
        for (const Mark& m : c.events) {
            out.beginArray()
                .str(EVENT_NAMES[static_cast<size_t>(m.what)])
                .integer(m.tick - c.startTick)
                .integer(m.value)
                .endArray();
        }
        out.endArray();
        out.key("runs").beginArray();
        for (const Run& r : c.runs) {
            out.integer(signedTicks(r));
        }
        out.endArray();
        out.endObject();
    }
    out.endArray();
    out.endObject();
}
