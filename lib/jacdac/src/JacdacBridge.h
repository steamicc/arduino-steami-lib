// SPDX-License-Identifier: GPL-3.0-or-later
// Exchange buffer of the Jacdac frames with a web page, which reads and writes the RAM of the
// board through the debug probe while the sketch runs: the Jacdac tab of the STeaMi Python editor,
// the dashboard of the wiki. Same layout as in MicroPython (jacdac_bridge.h) and MakeCode.
// Contract: docs/superpowers/specs/2026-12-28-jacdac-usb-bridge-design.md of
// micropython-steami-lib.
//
// Nothing here is protected from interrupts: the caller does it.
#pragma once

#include <stddef.h>
#include <stdint.h>

constexpr uint8_t JACDAC_BRIDGE_QUEUE = 10;
constexpr uint8_t JACDAC_BRIDGE_FRAME_WORDS = 63;  // 252 bytes: a header of 12, 240 of packets

/// No constructor and no initial value: it lies in a memory that nothing clears at the start.
struct JacdacBridge {
    // What the page reads and writes.
    uint8_t magic[8];
    uint8_t irqn;  // the interrupt that the page raises
    uint8_t padding[3];
    volatile uint32_t toHost[64];
    volatile uint32_t toBoard[64];  // not read by this version

    // The frames that wait for the page.
    uint32_t queue[JACDAC_BRIDGE_QUEUE][JACDAC_BRIDGE_FRAME_WORDS];
    uint8_t first;
    uint8_t count;

    /// Sets every field.
    void begin(uint8_t interrupt);

    /// Gives a frame of `n` bytes to the page, or to the queue. Lost when nobody has read since
    /// begin(), when the queue is full, or when `n` is not its size.
    void log(const uint8_t* frame, size_t n);

    /// Gives the next frame of the queue, if the page has taken the last one.
    void next();
};
