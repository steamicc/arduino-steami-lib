// SPDX-License-Identifier: GPL-3.0-or-later
// The silence the port asks for before it sends a frame, apart from the hardware.
#pragma once

#include <stddef.h>
#include <stdint.h>

/// True when the line stayed quiet for `windowUs` microseconds: never low, and no byte received.
/// False at once when the line is low. Interrupts stay on: a handler of the sketch may hide a
/// byte from the looks at the level, so the count of bytes received is compared at the end.
///
/// `Line` gives `uint32_t now()` (microseconds), `bool low()` (the line is low, or a byte is
/// being received) and `size_t received()` (any count that changes with each byte, as the DMA
/// counter of the ring).
///
/// A module that has sent its start pulse sends its first byte 46 to 89 us later: a window
/// longer than that gap sees the start bit of that byte.
template <typename Line>
bool jacdacLineQuiet(Line& line, uint32_t windowUs) {
    const size_t before = line.received();
    const uint32_t t0 = line.now();
    do {
        if (line.low()) {
            return false;
        }
    } while (line.now() - t0 < windowUs);
    return !line.low() && line.received() == before;
}
