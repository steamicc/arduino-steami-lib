// SPDX-License-Identifier: GPL-3.0-or-later

#include "PhysicalCheck.h"

#include <errno.h>
#include <stdlib.h>

#include "PhysicalConst.h"

static const size_t MAX_ENTRIES = 64;
static const char* const DROP_NAMES[] = {"", "timeout", "short", "crc", "size", "uart"};

static bool isCommand(const std::vector<uint8_t>& bytes) {
    return bytes.size() >= 4 && (bytes[3] & 0x01);
}

static bool older(uint32_t now, uint32_t then, uint32_t ms) {
    return static_cast<int32_t>(now - then) > static_cast<int32_t>(ms);
}

uint32_t PhysicalCheck::keyOf(const uint8_t* f) {
    return static_cast<uint32_t>(f[0]) | static_cast<uint32_t>(f[1]) << 8 |
           static_cast<uint32_t>(f[2]) << 16 | static_cast<uint32_t>(f[3]) << 24;
}

static std::vector<uint8_t> bytesOf(uint32_t key) {
    return {static_cast<uint8_t>(key), static_cast<uint8_t>(key >> 8),
            static_cast<uint8_t>(key >> 16), static_cast<uint8_t>(key >> 24)};
}

void PhysicalCheck::prune(uint32_t nowMs) {
    size_t kept = 0;
    for (size_t i = 0; i < entries_.size(); i++) {
        if (!older(nowMs, entries_[i].ms, VERDICT_MS))
            entries_[kept++] = entries_[i];
        else
            // No frame took it: its drop and panic still count. Only its first bytes are known.
            count(entries_[i], bytesOf(entries_[i].key));
    }
    entries_.resize(kept);
}

// The oldest verdict with this key, removed: two identical frames take two verdicts.
bool PhysicalCheck::take(uint32_t key, Entry& entry) {
    for (size_t i = 0; i < entries_.size(); i++) {
        if (entries_[i].key == key) {
            entry = entries_[i];
            entries_.erase(entries_.begin() + static_cast<long>(i));
            return true;
        }
    }
    return false;
}

// Counts a judged frame; true when it is dropped. A verdict is counted once: when a frame takes
// it (settle) or when it expires unclaimed (prune), never both, since take() removes it.
bool PhysicalCheck::count(const Entry& entry, const std::vector<uint8_t>& frame) {
    const Verdict& verdict = entry.verdict;
    counters_.frames++;
    if (verdict.wouldPanic)
        counters_.wouldPanic++;
    if (verdict.drop == Drop::None)
        return false;
    counters_.dropped++;
    counters_.drop[static_cast<size_t>(verdict.drop)]++;
    if (trace_)
        trace_->capture(DROP_NAMES[static_cast<size_t>(verdict.drop)], frame, entry.position);
    return true;
}

void PhysicalCheck::settle(const uint8_t* f, size_t n, const Entry& entry, uint32_t nowMs) {
    if (!count(entry, std::vector<uint8_t>(f, f + n)))
        deliverFrame(emulator_, f, n, nowMs);
}

void PhysicalCheck::frame(const uint8_t* f, size_t n, uint32_t nowMs) {
    if (!on_ || n < 4 || !(f[3] & 0x01)) {  // the emulator's own frames, or the check is off
        deliverFrame(emulator_, f, n, nowMs);
        return;
    }
    prune(nowMs);
    Entry entry;
    if (take(keyOf(f), entry))
        settle(f, n, entry, nowMs);
    else
        held_.push_back({std::vector<uint8_t>(f, f + n), nowMs, tracePosition()});
}

void PhysicalCheck::releaseHeld(uint32_t nowMs, bool all) {
    std::vector<Held> pending;
    pending.swap(held_);
    for (Held& h : pending) {
        Entry entry;
        if (!all && take(keyOf(h.data.data()), entry)) {
            settle(h.data.data(), h.data.size(), entry, h.since);
        } else if (all || older(nowMs, h.since, HOLD_MS - 1)) {
            if (!all) {
                counters_.unmeasured++;
                if (trace_)
                    trace_->capture("unmeasured", h.data, h.position);
            }
            deliverFrame(emulator_, h.data.data(), h.data.size(), h.since);
        } else {
            held_.push_back(std::move(h));
        }
    }
}

void PhysicalCheck::poll(uint32_t nowMs) {
    if (!on_)
        return;
    prune(nowMs);
    if (held_.empty())
        return;
    releaseHeld(nowMs, false);
}

void PhysicalCheck::sending(const uint8_t* f, size_t n) {
    if (!on_)
        return;
    own_.assign(f, f + n);
    if (trace_)
        trace_->event(LineTrace::Event::Sent, trace_->now(), static_cast<uint32_t>(n));
}

void PhysicalCheck::sent() {
    if (!on_)
        return;
    counters_.sent++;
    if (seen())
        return;
    counters_.garbled++;
    if (trace_)
        trace_->capture("garbled", own_, tracePosition());
    own_.clear();
}

void PhysicalCheck::shapes(const std::vector<FrameShape>& list, uint32_t nowMs) {
    if (!on_)
        return;
    for (const FrameShape& s : list) {
        const bool command = isCommand(s.bytes);
        if (!own_.empty() && s.bytes == own_)
            own_.clear();
        if (command) {
            Counters& c = counters_;
            if (s.startPulse < SPEC_START_PULSE_MIN || s.startPulse > SPEC_START_PULSE_MAX)
                c.startPulse++;
            if (s.startGap < SPEC_START_GAP_MIN || s.startGap > SPEC_START_GAP_MAX)
                c.startGap++;
            if (s.maxByteGap > SPEC_BYTE_GAP_MAX)
                c.byteGap++;
            if (!s.hasEnd || s.endGap > SPEC_END_GAP_MAX)
                c.endGap++;
            if (!s.hasEnd || s.endPulse < SPEC_END_PULSE_MIN || s.endPulse > SPEC_END_PULSE_MAX)
                c.endPulse++;
            if (prevCommand_ && s.hasFrameGap) {
                if (s.frameGap < SPEC_FRAME_GAP_MIN)
                    c.frameGap++;
                if (s.frameGap < c.frameGapMin)
                    c.frameGapMin = s.frameGap;
            }
            last_.any = true;
            last_.shape = s;
            last_.shape.bytes.clear();  // the measures only
            last_.shape.runs.clear();
            if (entries_.size() >= MAX_ENTRIES)
                entries_.erase(entries_.begin());
            entries_.push_back(
                {keyOf(s.bytes.data()), nowMs, judgeFrame(s, settings_), tracePosition()});
        }
        prevCommand_ = command;
    }
    prune(nowMs);
    if (!held_.empty())
        releaseHeld(nowMs, false);
}

bool PhysicalCheck::start(std::string& err) {
    if (!on_) {
        if (!line_.start()) {
            err = "cannot start the sampler";
            return false;
        }
        on_ = true;
        if (trace_)
            trace_->clearCaptures();
    }
    counters_ = Counters();
    entries_.clear();
    own_.clear();
    prevCommand_ = false;
    lostBase_ = line_.lostSamples();
    return true;
}

void PhysicalCheck::stop() {
    if (!on_)
        return;
    releaseHeld(0, true);
    entries_.clear();
    counters_ = Counters();  // while off, `physical` answers zero counters
    line_.stop();
    on_ = false;
}

void PhysicalCheck::reset(uint32_t) {
    stop();
    settings_ = ReceiverSettings();
    counters_ = Counters();
    last_ = Measures();
    if (trace_)
        trace_->clearCaptures();
    prevCommand_ = false;
}

bool PhysicalCheck::setting(const std::string& text, int64_t high, uint32_t& target,
                            std::string& err) {
    char* end = nullptr;
    errno = 0;
    long long value = strtoll(text.c_str(), &end, 10);
    if (text.empty() || *end != '\0' || errno == ERANGE) {
        err = "invalid number " + text;
        return false;
    }
    if (value < 0 || value > high) {
        err = "value out of range";
        return false;
    }
    target = static_cast<uint32_t>(value);
    return true;
}

bool PhysicalCheck::command(const std::vector<std::string>& args, Json& out, std::string& err) {
    if (args.empty()) {
        write(out);
        return true;
    }
    const std::string& what = args[0];
    if (what == "trace" && trace_) {
        if (args.size() != 1) {
            err = "wrong number of arguments";
            return false;
        }
        trace_->write(out);
        trace_->clearCaptures();
        return true;
    }
    if (what == "on" || what == "off") {
        if (args.size() != 1) {
            err = "wrong number of arguments";
            return false;
        }
        if (what == "on") {
            if (!start(err))
                return false;
        } else {
            stop();
        }
    } else if (what == "rx_ready" || what == "panic_window") {
        if (args.size() != 2) {
            err = "wrong number of arguments";
            return false;
        }
        bool rx = what == "rx_ready";
        if (!setting(args[1], rx ? 200 : 20, rx ? settings_.rxReadyUs : settings_.panicWindowUs,
                     err))
            return false;
    } else {
        err = "unknown physical option " + what;
        return false;
    }
    out.beginObject().endObject();
    return true;
}

// Reads and clears the counters, not the settings nor the last measures.
void PhysicalCheck::write(Json& out) {
    const Counters& c = counters_;
    uint64_t lost = 0;
    if (on_) {
        uint64_t now = line_.lostSamples();
        lost = now > lostBase_ ? now - lostBase_ : 0;  // the raw count may jitter down
        lostBase_ = now;
    }
    out.beginObject();
    out.key("on").boolean(on_);
    out.key("rx_ready_us").integer(settings_.rxReadyUs);
    out.key("panic_window_us").integer(settings_.panicWindowUs);
    out.key("frames").integer(c.frames);
    out.key("unmeasured").integer(c.unmeasured);
    // Received but not counted yet: a frame waiting for its verdict, a verdict for its frame.
    out.key("pending").integer(static_cast<int64_t>(held_.size() + entries_.size()));
    out.key("sent").integer(c.sent);
    out.key("garbled").integer(c.garbled);
    out.key("lost_samples").integer(static_cast<int64_t>(lost));
    out.key("dropped").integer(c.dropped);
    out.key("would_panic").integer(c.wouldPanic);
    out.key("drop").beginObject();
    for (size_t i = 1; i < 6; i++)
        out.key(DROP_NAMES[i]).integer(c.drop[i]);
    out.endObject();
    out.key("out_of_spec").beginObject();
    out.key("start_pulse").integer(c.startPulse);
    out.key("start_gap").integer(c.startGap);
    out.key("byte_gap").integer(c.byteGap);
    out.key("end_gap").integer(c.endGap);
    out.key("end_pulse").integer(c.endPulse);
    out.key("frame_gap").integer(c.frameGap);
    out.endObject();
    auto measure = [&out](const char* name, bool present, uint32_t ticks) {
        out.key(name);
        if (present)
            out.centi(static_cast<int64_t>(ticks) * 25);  // a tick is 0.25 us
        else
            out.null();
    };
    measure("frame_gap_min_us", c.frameGapMin != UINT32_MAX, c.frameGapMin);
    out.key("last").beginObject();
    const FrameShape& s = last_.shape;
    measure("start_pulse_us", last_.any, s.startPulse);
    measure("start_gap_us", last_.any, s.startGap);
    measure("byte_gap_us", last_.any, s.maxByteGap);
    measure("end_gap_us", last_.any && s.hasEnd, s.endGap);
    measure("end_pulse_us", last_.any && s.hasEnd, s.endPulse);
    measure("frame_gap_us", last_.any && s.hasFrameGap, s.frameGap);
    out.endObject();
    out.endObject();
    counters_ = Counters();
}
