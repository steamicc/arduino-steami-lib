// SPDX-License-Identifier: GPL-3.0-or-later
// The gate of the physical check: between the frame scanner and the emulator, it accepts or drops
// each frame the tested board sends by the verdict of the receiver model, and counts the
// deviations from the Jacdac physical layer. No Arduino header: it builds in the native env, and
// the time comes from the `nowMs` arguments only.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "EmulatorCore.h"
#include "FrameScanner.h"
#include "LineDecoder.h"
#include "LineTrace.h"
#include "ModuleReceiver.h"

// The sampler of the line, as the check sees it.
class LineControl {
   public:
    virtual ~LineControl() = default;
    virtual bool start() = 0;
    virtual void stop() = 0;
    virtual uint64_t lostSamples() = 0;  // timer requests the DMA did not serve, since start()
};

class PhysicalCheck : public FrameSink, public PhysicalHook {
   public:
    static const uint32_t VERDICT_MS = 10;  // a verdict stays this long to meet its frame
    static const uint32_t HOLD_MS = 5;      // a frame without a verdict is held at most this long

    PhysicalCheck(Emulator& e, LineControl& line) : emulator_(e), line_(line) {}

    // The shapes the decoder found, as of `nowMs`.
    void shapes(const std::vector<FrameShape>& s, uint32_t nowMs);
    // Retries the held frames; delivers those held for HOLD_MS as unmeasured.
    void poll(uint32_t nowMs);

    // Around each frame the emulator sends: the line must carry it as it was sent. If it does not,
    // the tested board was sending too, and its frame is lost as well.
    void sending(const uint8_t* f, size_t n);
    bool seen() const { return own_.empty(); }  // a shape had the bytes of the frame
    void sent();                                // counts the frame, and captures it if not seen

    bool on() const { return on_; }
    // Asks `trace` for a capture at each unmeasured, dropped or garbled frame (`physical trace`).
    // Not owned.
    void attachTrace(LineTrace* trace) { trace_ = trace; }

    bool command(const std::vector<std::string>& args, Json& out, std::string& err) override;
    // Like `physical off`, with the settings back to their defaults and the counters cleared.
    void reset(uint32_t nowMs) override;

    void frame(const uint8_t* f, size_t n, uint32_t nowMs) override;
    void badCrc() override { emulator_.badCrc(); }

   private:
    struct Entry {  // the verdict on a command frame, found by its first four bytes
        uint32_t key;
        uint32_t ms;
        Verdict verdict;
        uint32_t position;  // of the trace when the shape came
    };
    struct Held {
        std::vector<uint8_t> data;
        uint32_t since;
        uint32_t position;  // of the trace when the frame came
    };
    struct Measures {  // the last command frame, in ticks
        bool any = false;
        FrameShape shape;
    };
    struct Counters {
        uint32_t frames = 0, unmeasured = 0, dropped = 0, wouldPanic = 0;
        uint32_t sent = 0, garbled = 0;  // frames of the emulator
        uint32_t drop[6] = {};           // by Drop
        uint32_t startPulse = 0, startGap = 0, byteGap = 0, endGap = 0, endPulse = 0, frameGap = 0;
        uint32_t frameGapMin = UINT32_MAX;  // smallest gap between two command frames, in ticks
    };

    static uint32_t keyOf(const uint8_t* f);
    void prune(uint32_t nowMs);
    bool take(uint32_t key, Entry& entry);
    bool count(const Entry& entry, const std::vector<uint8_t>& frame);
    void settle(const uint8_t* f, size_t n, const Entry& entry, uint32_t nowMs);
    uint32_t tracePosition() const { return trace_ ? trace_->position() : 0; }
    void releaseHeld(uint32_t nowMs, bool all);
    bool start(std::string& err);
    void stop();
    void write(Json& out);
    bool setting(const std::string& text, int64_t high, uint32_t& target, std::string& err);

    Emulator& emulator_;
    LineControl& line_;
    LineTrace* trace_ = nullptr;
    bool on_ = false;
    ReceiverSettings settings_;
    Counters counters_;
    Measures last_;
    bool prevCommand_ = false;  // the previous shape was a command frame
    uint64_t lostBase_ = 0;
    std::vector<Entry> entries_;
    std::vector<Held> held_;
    std::vector<uint8_t> own_;  // the frame being sent, until a shape has its bytes
};
