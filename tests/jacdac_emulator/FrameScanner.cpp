// SPDX-License-Identifier: GPL-3.0-or-later

#include "FrameScanner.h"

void deliverFrame(Emulator& emulator, const uint8_t* f, size_t n, uint32_t nowMs) {
    std::vector<JacdacPacket> packets;
    JacdacPacket packet;
    size_t pos = JACDAC_HEADER_SIZE;
    while (jacdacNextPacket(f, 0, n, pos, packet))
        packets.push_back(packet);
    emulator.receive(f[3], f + 4, packets, static_cast<uint16_t>(f[0] | f[1] << 8), nowMs);
}

namespace {
// Straight to the emulator, as the scanner did before the physical check.
class DirectSink : public FrameSink {
   public:
    explicit DirectSink(Emulator& e) : emulator_(e) {}
    void frame(const uint8_t* f, size_t n, uint32_t nowMs) override {
        deliverFrame(emulator_, f, n, nowMs);
    }
    void badCrc() override { emulator_.badCrc(); }

   private:
    Emulator& emulator_;
};
}  // namespace

void FrameScanner::feed(const uint8_t* data, size_t n, Emulator& emulator, uint32_t nowMs) {
    DirectSink sink(emulator);
    feed(data, n, sink, nowMs);
}

void FrameScanner::feed(const uint8_t* data, size_t n, FrameSink& sink, uint32_t nowMs) {
    buf_.insert(buf_.end(), data, data + n);
    const uint8_t* buf = buf_.data();
    const size_t total = buf_.size();
    size_t i = 0;
    bool havePending = false;  // first place where a frame may still be arriving
    size_t pending = 0;
    bool dirty = dirty_;
    bool dirtyAtPending = false;
    while (i + JACDAC_HEADER_SIZE <= total) {
        int end = jacdacFrameEnd(buf, i, total);
        if (end < 0) {
            const size_t size = buf[i + 2];
            if (!havePending && size >= JACDAC_MIN_SIZE && size <= MAX_SIZE &&
                i + JACDAC_HEADER_SIZE + size > total) {
                havePending = true;
                pending = i;
                dirtyAtPending = dirty;
            }
            if (buf[i])  // break bytes are 0x00: anything else is a lost or broken frame
                dirty = true;
            i++;
            continue;
        }
        if (dirty) {  // one run of skipped bytes, one count
            sink.badCrc();
            dirty = false;
        }
        sink.frame(buf + i, static_cast<size_t>(end) - i, nowMs);
        i = static_cast<size_t>(end);
        havePending = false;  // a whole frame after it: that start was noise
    }
    if (havePending) {  // a tail that may still be a frame is judged when it is resolved
        i = pending;
        dirty = dirtyAtPending;
    }
    dirty_ = dirty;
    const size_t from = total > KEEP && total - KEEP > i ? total - KEEP : i;
    buf_.erase(buf_.begin(), buf_.begin() + from);
}
