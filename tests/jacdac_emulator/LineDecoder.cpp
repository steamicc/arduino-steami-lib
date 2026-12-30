// SPDX-License-Identifier: GPL-3.0-or-later
#include "LineDecoder.h"

#include <algorithm>
#include <utility>

namespace {
constexpr uint32_t BIT_TICKS = SAMPLES_PER_US;  // 1 Mbit/s
constexpr uint32_t BYTE_BITS = 10;              // start, 8 data, stop
}  // namespace

void LineDecoder::reset() {
    buf_.clear();
    clock_ = 0;
    openLevel_ = 0;
    openTicks_ = 0;
    state_ = State::Idle;
    ri_ = 0;
    prevLevel_ = 0;
    prevTicks_ = 0;
    frameIdx_ = cur_ = 0;
    cursor_ = 0;
    firstByte_ = true;
    shape_ = FrameShape();
    haveLastEnd_ = false;
    lastEnd_ = 0;
    if (trace_) {
        trace_->clear();
    }
}

void LineDecoder::append(const Run& run) {
    if (run.ticks == 0) {
        return;
    }
    if (!buf_.empty() && buf_.back().level == run.level) {
        buf_.back().ticks += run.ticks;
    } else {
        buf_.push_back(Item{run.level, run.ticks, clock_});
    }
    clock_ += run.ticks;
    if (trace_) {
        trace_->run(run);
    }
}

LineDecoder::Item LineDecoder::at(size_t k) const {
    return k < buf_.size() ? buf_[k] : Item{openLevel_, openTicks_, clock_};
}

void LineDecoder::feed(const Run* runs, size_t n, std::vector<FrameShape>& out, const Run* open) {
    for (size_t i = 0; i < n; ++i) {
        append(runs[i]);
    }
    // Same level as the last run (only when the caller split a run): it is one run.
    openLevel_ = open ? open->level : 0;
    openTicks_ = open ? open->ticks : 0;
    if (openTicks_ > 0 && !buf_.empty() && buf_.back().level == openLevel_) {
        openTicks_ = 0;  // cannot be told from the finished run growing: wait for it
    }
    for (bool progress = true; progress;) {
        progress = state_ == State::Idle ? stepIdle() : stepFrame(out);
    }
    if (trace_) {
        trace_->state(state_ == State::Frame, openLevel_, openTicks_);
    }
    // Drop what is behind us.
    size_t keep = std::min(state_ == State::Idle ? ri_ : frameIdx_, buf_.size());
    buf_.erase(buf_.begin(), buf_.begin() + keep);
    ri_ -= std::min(ri_, keep);
    frameIdx_ -= std::min(frameIdx_, keep);
    cur_ -= std::min(cur_, keep);
}

// A start pulse is a low run longer than the minimum, after a high run of at least the idle time.
bool LineDecoder::stepIdle() {
    if (ri_ >= buf_.size()) {
        return false;
    }
    const Item& it = buf_[ri_];
    const bool idleBefore = prevLevel_ == 1 && prevTicks_ >= IDLE_MIN_TICKS;
    if (it.level == 0 && it.ticks > START_PULSE_MIN_TICKS && idleBefore) {
        shape_ = FrameShape();
        shape_.startPulse = it.ticks;
        if (haveLastEnd_) {
            shape_.hasFrameGap = true;
            shape_.frameGap = static_cast<uint32_t>(it.start - lastEnd_);
        }
        frameIdx_ = ri_;
        cur_ = ri_ + 1;
        cursor_ = it.start + it.ticks;
        firstByte_ = true;
        state_ = State::Frame;
        tell(LineTrace::Event::Start, it.start, it.ticks);
        return true;
    }
    if (it.level == 0 && it.ticks > START_PULSE_MIN_TICKS) {
        tell(LineTrace::Event::Ignored, it.start, prevLevel_ == 1 ? prevTicks_ : 0);
    }
    prevLevel_ = it.level;
    prevTicks_ = it.ticks;
    ++ri_;
    return true;
}

void LineDecoder::goIdle(size_t at) {
    state_ = State::Idle;
    ri_ = at;
    prevLevel_ = buf_[at - 1].level;
    prevTicks_ = buf_[at - 1].ticks;
    shape_ = FrameShape();
}

void LineDecoder::abandon(uint32_t gap) {
    tell(LineTrace::Event::Abandoned, buf_[frameIdx_].start, gap);
    goIdle(frameIdx_ + 1);
}

// Finishes the shape at endTick (end of the end pulse, or of the last stop bit) and resumes at the
// run holding endTick, or after it when the shape has an end pulse in endIdx.
void LineDecoder::emit(size_t endIdx, uint64_t endTick, uint64_t lastEndTick,
                       std::vector<FrameShape>& out) {
    const uint64_t frameStart = buf_[frameIdx_].start;
    for (size_t k = frameIdx_; k < total() && at(k).start < endTick; ++k) {
        const Item it = at(k);
        const uint64_t from = std::max(it.start, frameStart);
        const uint64_t to = std::min(it.start + it.ticks, endTick);
        if (to > from && shape_.runs.size() < SHAPE_RUNS_MAX) {
            shape_.runs.push_back(Run{it.level, static_cast<uint32_t>(to - from)});
        }
    }
    haveLastEnd_ = true;
    lastEnd_ = lastEndTick;
    const size_t resume = shape_.hasEnd ? endIdx + 1 : endIdx;
    tell(LineTrace::Event::Shape, frameStart, static_cast<uint32_t>(shape_.bytes.size()));
    out.push_back(std::move(shape_));
    goIdle(resume);
}

bool LineDecoder::stepFrame(std::vector<FrameShape>& out) {
    // The run holding the cursor. The run in progress is never passed over: it may still grow past
    // the cursor, and it may be the start bit of a byte that comes a tick early.
    while (cur_ < buf_.size() && buf_[cur_].start + buf_[cur_].ticks <= cursor_) {
        ++cur_;
    }
    if (cur_ >= total() || at(cur_).start + at(cur_).ticks <= cursor_) {
        return false;
    }
    // The low run that comes next (its falling edge), which has to be in buf_ (finished).
    size_t li;
    const Item holder = at(cur_);
    if (holder.level == 1) {
        const uint32_t bound = firstByte_ ? FIRST_EDGE_MAX_TICKS : END_SEARCH_TICKS;
        if (holder.start + holder.ticks - cursor_ >= bound) {  // no edge coming
            if (firstByte_) {  // a lone start pulse: the gap saturates at the bound
                shape_.startGap = bound;
                emit(cur_, cursor_ + bound, cursor_, out);
            } else {
                emit(cur_, cursor_, cursor_, out);
            }
            return true;
        }
        if (cur_ + 1 >= buf_.size()) {
            return false;
        }
        li = cur_ + 1;
    } else {
        if (cur_ >= buf_.size()) {  // the low run in progress: its length is not known yet
            return false;
        }
        li = cur_;
    }
    const Item& low = buf_[li];
    const uint64_t gap = low.start > cursor_ ? low.start - cursor_ : 0;

    if (low.ticks > START_PULSE_MIN_TICKS) {  // where a start bit is expected: the end pulse
        if (firstByte_) {
            // After an idle-long high this is a new start pulse: the first one stays alone.
            if (gap >= IDLE_MIN_TICKS) {
                shape_.startGap = static_cast<uint32_t>(gap);
                emit(li, low.start, cursor_, out);
            } else {
                abandon(static_cast<uint32_t>(gap));
            }
            return true;
        }
        shape_.hasEnd = true;
        shape_.endGap = static_cast<uint32_t>(gap);
        shape_.endPulse = low.ticks;
        emit(li, low.start + low.ticks, low.start + low.ticks, out);
        return true;
    }

    // A byte: each bit read at its middle.
    const uint64_t t = low.start;
    const uint64_t dataEnd = clock_ + openTicks_;
    const uint64_t stopMid = t + (BYTE_BITS - 1) * BIT_TICKS + BIT_TICKS / 2;
    if (dataEnd <= stopMid) {
        return false;
    }
    uint8_t value = 0;
    size_t k = li;
    for (uint32_t bit = 1; bit < BYTE_BITS - 1; ++bit) {
        const uint64_t mid = t + bit * BIT_TICKS + BIT_TICKS / 2;
        while (at(k).start + at(k).ticks <= mid) {
            ++k;
        }
        value |= static_cast<uint8_t>(at(k).level << (bit - 1));
    }
    while (at(k).start + at(k).ticks <= stopMid) {
        ++k;
    }
    const bool stopLow = at(k).level == 0;
    if (stopLow && k >= buf_.size()) {  // the end pulse is still in progress
        return false;
    }

    if (firstByte_) {
        shape_.startGap = static_cast<uint32_t>(gap);
        firstByte_ = false;
    } else {
        shape_.maxByteGap = std::max(shape_.maxByteGap, static_cast<uint32_t>(gap));
    }
    if (shape_.bytes.size() < SHAPE_BYTES_MAX) {
        shape_.bytes.push_back(value);
    }
    if (stopLow) {  // the stop bit read low is the end pulse
        const uint64_t stopStart = t + (BYTE_BITS - 1) * BIT_TICKS;
        const uint64_t pulseEnd = buf_[k].start + buf_[k].ticks;
        shape_.hasEnd = true;
        shape_.endGap = 0;
        shape_.endPulse = static_cast<uint32_t>(pulseEnd - stopStart);
        emit(k, pulseEnd, pulseEnd, out);
        return true;
    }
    cursor_ = t + BYTE_BITS * BIT_TICKS;
    cur_ = li;
    return true;
}
