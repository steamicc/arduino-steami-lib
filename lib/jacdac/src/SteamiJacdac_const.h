// SPDX-License-Identifier: GPL-3.0-or-later
// Jacdac protocol values and the timings measured on the V1c bench.
#pragma once

#include <stdint.h>

// Frame flags.
constexpr uint8_t JACDAC_CMD_FLAG = 0x01;
constexpr uint8_t JACDAC_ACK_FLAG = 0x02;
constexpr uint8_t JACDAC_CLASS_FLAG = 0x04;  // the identifier is a service class, not a device
constexpr uint8_t JACDAC_VNEXT_FLAG = 0x80;  // reserved: another layout, the frame is dropped

// Service indexes and commands.
constexpr uint8_t JACDAC_INDEX_MASK = 0x3F;  // the two high bits of the byte are not the index
constexpr uint8_t JACDAC_CONTROL = 0;
constexpr uint8_t JACDAC_BROADCAST = 0x3D;
constexpr uint8_t JACDAC_ACK_INDEX = 0x3F;
constexpr uint16_t JACDAC_GET = 0x1000;
constexpr uint16_t JACDAC_SET = 0x2000;
constexpr uint16_t JACDAC_EVENT = 0x8000;
constexpr uint16_t JACDAC_ANNOUNCE = 0x0000;
// Flags of the board's own announce: acks, broadcast, frames, client (second byte).
constexpr uint8_t JACDAC_CLIENT_FLAGS = 0x0F;
constexpr uint8_t JACDAC_RESTARTS_MAX = 15;
constexpr uint16_t JACDAC_IDENTIFY = 0x0081;
constexpr uint16_t JACDAC_REG_READING = 0x101;
constexpr uint16_t JACDAC_REG_PRODUCT = 0x181;

// Service class of the Power module.
constexpr uint32_t JACDAC_POWER_CLASS = 0x1FA4C95A;

// Frame layout.
constexpr uint8_t JACDAC_HEADER_SIZE = 12;
constexpr uint8_t JACDAC_MIN_SIZE = 4;
constexpr uint8_t JACDAC_MAX_SIZE = 240;
constexpr uint8_t JACDAC_ID_SIZE = 8;

// Timings (ms) from the spec and the MicroPython reference.
constexpr uint32_t JACDAC_DISCOVERY_MS = 600;  // KittenBot modules ignore the announce request
constexpr uint32_t JACDAC_GONE_MS = 2000;
// No announce of any module for so long: the chain is off. Under JACDAC_GONE_MS - 500, because
// the modules of a chain that goes off are forgotten one after the other, up to 500 ms apart.
constexpr uint32_t JACDAC_SILENT_MS = 1400;
constexpr uint32_t JACDAC_CHECK_MS = 200;
constexpr uint32_t JACDAC_ANNOUNCE_MS = 500;
constexpr uint32_t JACDAC_TIMEOUT_MS = 30;
constexpr uint8_t JACDAC_RETRIES = 2;
// A get or a set sends again, without counting the try, a frame left without answer whose start
// gap was stretched by an interrupt: real modules ignore such a frame. At most this many times
// per call.
constexpr uint8_t JACDAC_EXTRA_TRIES = 2;
// get() reuses a reply younger than this: 20 GET/s per register at most, as in MicroPython.
constexpr uint32_t JACDAC_KEEP_MS = 50;
// Replies kept at once, and the longest one kept (the longest reading, three forces of the
// accelerometer, is 12 bytes): a longer reply is asked again at each get().
constexpr uint8_t JACDAC_MAX_KEPT = 16;
constexpr uint8_t JACDAC_KEPT_SIZE = 12;

// Physical layer (µs), measured on the bench.
constexpr uint32_t JACDAC_BREAK_US = 11;
constexpr uint32_t JACDAC_GAP_US = 60;
// A start gap longer than JACDAC_GAP_US by more than this was stretched by an interrupt.
constexpr uint32_t JACDAC_GAP_SLACK_US = 40;
constexpr uint32_t JACDAC_FINAL_BREAK_US = 12;
// From the break request of the USART to the release of the line: the last byte (10 us) leaves,
// then the break (10 us) holds the line low.
constexpr uint32_t JACDAC_LAST_BYTE_US = 12;
// The break is over at most 30 us after it was armed: the byte being sent, the last one, the
// break. send() does not wait for it any longer.
constexpr uint32_t JACDAC_END_WAIT_US = 40;
// Real modules restart when a frame of the board starts less than 1 ms after the end of its
// previous one.
constexpr uint32_t JACDAC_APART_US = 1000;
// Looks at the line before a frame: one after the wait of 1 ms, the others 100 us apart.
constexpr uint8_t JACDAC_BUSY_TRIES = 10;
constexpr uint32_t JACDAC_BUSY_WAIT_US = 100;
// Prototype, to be measured on the bench: the silence the port of the board asks for before a
// frame (line never low, no byte received). Longer than the start gap of a module (46 us
// measured, 60 to 89 us in the specification), so a module between its start pulse and its first
// byte is seen. 0: the look of before, the busy flag of the USART alone. A build chooses with
// -DSTEAMI_JACDAC_QUIET_US=<us>.
#ifndef STEAMI_JACDAC_QUIET_US
#define STEAMI_JACDAC_QUIET_US 100
#endif
constexpr uint32_t JACDAC_QUIET_US = STEAMI_JACDAC_QUIET_US;

// Replay in the background of what a driver wrote, after the announce of a restart: one frame
// per step, the first one a step after the announce was read. A module that restarts again less
// than JACDAC_REPLAY_APART_MS after a frame replayed to it is replayed once that time has passed,
// and JACDAC_REPLAY_ROW times in a row at most without a write of the sketch in between (a replay
// that overloads its module must not loop). What a call of the sketch wrote without an
// acknowledgement goes again a step later: counted in the row, but not in that time.
constexpr uint32_t JACDAC_REPLAY_STEP_MS = 50;
constexpr uint32_t JACDAC_REPLAY_APART_MS = 2000;
constexpr uint8_t JACDAC_REPLAY_ROW = 3;

// Receive buffers.
constexpr uint16_t JACDAC_RX_SIZE = 768;
constexpr uint16_t JACDAC_KEEP = 512;
constexpr uint16_t JACDAC_DMA_RING = 512;         // USART1 RX ring (JacdacUartPort)
constexpr uint32_t JACDAC_DMA_IRQ_PRIORITY = 15;  // the lowest
constexpr uint32_t JACDAC_SEND_IRQ_PRIORITY = 0;  // the top: it arms the end of a frame

// Event counter rule: kept if unknown, or 0 < (counter - last) & 0x7F < 64.
constexpr uint8_t JACDAC_COUNTER_MASK = 0x7F;
constexpr uint8_t JACDAC_COUNTER_WINDOW = 64;
// The copies of an event leave over 120 ms; the rest is the time a held sketch takes to read the
// last one. A new event with the counter and the code of the last one is lost in that window.
constexpr uint32_t JACDAC_COPIES_MS = 400;
// This long after an event, none of its copies is still to be sent: what is sent later is new.
constexpr uint32_t JACDAC_SENT_MS = 200;
