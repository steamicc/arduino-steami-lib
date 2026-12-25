// SPDX-License-Identifier: GPL-3.0-or-later
// Reading the circular DMA ring of the port, apart from the hardware.
#pragma once

#include <stddef.h>
#include <stdint.h>

/// Copies into `out` (at most `cap` bytes) what the DMA wrote since `tail`, and moves `tail`.
/// `remaining` is the DMA counter: it goes down from `size`, the size of the ring. A whole lap
/// between two reads cannot be told from nothing new.
inline size_t jacdacRingRead(const uint8_t* ring, size_t size, size_t remaining, uint16_t& tail,
                             uint8_t* out, size_t cap) {
    const size_t head = (size - remaining) % size;
    size_t n = 0;
    while (tail != head && n < cap) {
        out[n++] = ring[tail];
        tail = static_cast<uint16_t>((tail + 1) % size);
    }
    return n;
}
