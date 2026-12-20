// SPDX-License-Identifier: GPL-3.0-or-later
// Finds the Jacdac frames in the bytes of the line, ported from EmulatorBus._scan in
// jacdac_emulator.py (micropython-steami-lib). No Arduino header: it builds in the native env.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "EmulatorCore.h"
#include "SteamiJacdac_const.h"

// Where the scanner puts what it finds: whole frames (`n` bytes, header and payload) and the
// count of lost or broken ones.
class FrameSink {
   public:
    virtual ~FrameSink() = default;
    virtual void frame(const uint8_t* f, size_t n, uint32_t nowMs) = 0;
    virtual void badCrc() = 0;
};

// Parses a whole frame and hands its packets to Emulator::receive.
void deliverFrame(Emulator& e, const uint8_t* f, size_t n, uint32_t nowMs);

// Every whole frame goes to the sink (the overload on an Emulator delivers it at once). A run of
// skipped bytes that are not all 0x00 (0x00 is a break) counts one Emulator::badCrc, once a good
// frame follows. A tail that may still be a frame waits for the next feed. At most KEEP bytes are
// kept.
class FrameScanner {
   public:
    static const size_t KEEP = 512;
    static const size_t MAX_SIZE = 240;

    void feed(const uint8_t* data, size_t n, FrameSink& sink, uint32_t nowMs);
    void feed(const uint8_t* data, size_t n, Emulator& emulator, uint32_t nowMs);
    size_t buffered() const { return buf_.size(); }

   private:
    std::vector<uint8_t> buf_;
    bool dirty_ = false;  // bytes other than 0x00 skipped since the last whole frame
};
