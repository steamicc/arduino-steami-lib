// SPDX-License-Identifier: GPL-3.0-or-later
// Jacdac frames: CRC, packing, finding a frame in received bytes, reading its packets.
#pragma once

#include <stddef.h>
#include <stdint.h>

/// CRC-16-CCITT (poly 0x1021, init 0xFFFF) of buf[start, end).
uint16_t jacdacCrc16(const uint8_t* buf, size_t start, size_t end);

/// Writes one frame with one packet into `out`. Returns its length, or 0 if it does not fit
/// in `cap` bytes. The payload is padded to 4 bytes.
size_t jacdacPackFrame(uint8_t* out, size_t cap, const uint8_t deviceId[8], uint8_t flags,
                       uint8_t serviceIndex, uint16_t command, const uint8_t* payload, uint8_t len);

/// End of a valid frame starting at buf[start], or -1 (too short, longer than the norm, past n,
/// or bad CRC).
int jacdacFrameEnd(const uint8_t* buf, size_t start, size_t n);

/// One packet of a frame. The pointers point into the frame.
struct JacdacPacket {
    uint8_t flags;
    const uint8_t* deviceId;
    uint8_t serviceIndex;
    uint16_t command;
    const uint8_t* payload;
    uint8_t len;
};

/// Reads the packet at `pos` of the frame buf[start, end) and moves `pos` to the next one.
/// `pos` starts at start + 12. Returns false when no packet is left, or when the packet at `pos`
/// claims more bytes than the frame holds: it and what follows it are dropped.
bool jacdacNextPacket(const uint8_t* buf, size_t start, size_t end, size_t& pos, JacdacPacket& out);
