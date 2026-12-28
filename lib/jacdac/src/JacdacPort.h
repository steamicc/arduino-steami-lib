// SPDX-License-Identifier: GPL-3.0-or-later
// The Jacdac line as the bus sees it: the board's USART1 (JacdacUartPort), or a fake line in
// the native tests.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "SteamiJacdac_const.h"

class JacdacPort {
   public:
    virtual ~JacdacPort() = default;

    /// Starts the line. Called once, on the first use of the bus.
    virtual void begin() = 0;

    /// Copies the bytes received since the last call, in order, at most `cap`. Never waits.
    virtual size_t read(uint8_t* out, size_t cap) = 0;

    /// Sends one frame: break, gap, the bytes, final break. Returns once the line is released.
    virtual void send(const uint8_t* frame, size_t n) = 0;

    /// send() from the lowest priority interrupt: the other interrupts keep running, so the
    /// serial port of the sketch loses nothing.
    virtual void sendFromIsr(const uint8_t* frame, size_t n) = 0;

    /// Writes the device id of the board.
    virtual void boardId(uint8_t id[JACDAC_ID_SIZE]) = 0;

    /// True while a frame is arriving: the bus waits a little before sending. The port of the
    /// board takes up to JACDAC_QUIET_US to answer false: it watches the line for that long.
    virtual bool receiving() = 0;

    /// Told each whole frame decoded on the line, once, those of the board included: it hears
    /// itself. Held by the bus, so never called twice at the same time.
    virtual void heard(const uint8_t* /*frame*/, size_t /*n*/) {}
};

/// The port of the board, or nullptr where there is none. Weak outside the board: a simulator
/// defines its own. The native tests attach a fake line to the bus instead.
JacdacPort* jacdacDefaultPort();
