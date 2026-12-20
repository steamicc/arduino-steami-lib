// SPDX-License-Identifier: GPL-3.0-or-later
// Constants of the physical check of the Jacdac emulator: the sampling of the line and the
// windows of the Jacdac physical layer, all in ticks of the sampling clock (0.25 us).
#pragma once

#include <stdint.h>

constexpr uint32_t SAMPLE_HZ = 4000000;
constexpr uint32_t SAMPLES_PER_US = 4;
constexpr uint8_t LINE_BIT = 0x80;  // PB7 is bit 7 of a sample

// A start pulse is a low run longer than 9.5 us (more than 38 ticks) after a line that was high
// for at least 20 us (80 ticks).
constexpr uint32_t START_PULSE_MIN_TICKS = 38;  // excluded: a pulse must be > 38
constexpr uint32_t IDLE_MIN_TICKS = 80;

// Windows of the specification, inclusive: 11-15 us, 60-89 us, 0-80 us, 200 us.
constexpr uint32_t SPEC_START_PULSE_MIN = 44;
constexpr uint32_t SPEC_START_PULSE_MAX = 60;
constexpr uint32_t SPEC_START_GAP_MIN = 240;
constexpr uint32_t SPEC_START_GAP_MAX = 356;
constexpr uint32_t SPEC_BYTE_GAP_MAX = 320;
constexpr uint32_t SPEC_END_GAP_MAX = 320;
constexpr uint32_t SPEC_END_PULSE_MIN = 44;
constexpr uint32_t SPEC_END_PULSE_MAX = 60;
constexpr uint32_t SPEC_FRAME_GAP_MIN = 800;

// The decoder waits up to 1 ms of high line for the first data edge after a start pulse, and 200 us
// after the last stop bit for an end pulse.
constexpr uint32_t FIRST_EDGE_MAX_TICKS = 1000 * SAMPLES_PER_US;
constexpr uint32_t END_SEARCH_TICKS = 200 * SAMPLES_PER_US;
