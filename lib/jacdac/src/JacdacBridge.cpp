// SPDX-License-Identifier: GPL-3.0-or-later
#include "JacdacBridge.h"

#include <string.h>

#include "SteamiJacdac_const.h"

namespace {

constexpr uint8_t MAGIC[8] = {0x4A, 0x44, 0x6D, 0x78, 0xE9, 0xC0, 0xA6, 0xB0};
constexpr uint8_t NOBODY = 0xFF;  // the size before the first read of a page

// Size of the data, in the first word of a frame. 0: the place is free.
uint8_t dataSize(uint32_t word) {
    return static_cast<uint8_t>(word >> 16);
}

}  // namespace

void JacdacBridge::begin(uint8_t interrupt) {
    memset(this, 0, sizeof(*this));
    irqn = interrupt;
    toHost[0] = static_cast<uint32_t>(NOBODY) << 16;
    memcpy(magic, MAGIC, sizeof(magic));
}

void JacdacBridge::log(const uint8_t* frame, size_t n) {
    if (dataSize(toHost[0]) == NOBODY || n < JACDAC_HEADER_SIZE + JACDAC_MIN_SIZE ||
        n > JACDAC_HEADER_SIZE + JACDAC_MAX_SIZE ||
        n != static_cast<size_t>(JACDAC_HEADER_SIZE) + frame[2] || count == JACDAC_BRIDGE_QUEUE) {
        return;
    }
    memcpy(queue[(first + count) % JACDAC_BRIDGE_QUEUE], frame, n);
    count++;
    next();
}

void JacdacBridge::next() {
    if (count == 0 || dataSize(toHost[0]) != 0) {
        return;
    }
    const uint32_t* words = queue[first];
    const size_t n = (JACDAC_HEADER_SIZE + dataSize(words[0]) + 3U) / 4U;
    for (size_t i = 1; i < n; i++) {
        toHost[i] = words[i];
    }
    toHost[0] = words[0];  // last: it says that the frame is there
    first = static_cast<uint8_t>((first + 1) % JACDAC_BRIDGE_QUEUE);
    count--;
}
