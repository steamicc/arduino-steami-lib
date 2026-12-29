// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

#include "SteamiBoard.h"
#include "SteamiHandle.h"
#include "SteamiTypes.h"

/// One crocodile pad on the MCP23009E expander: STEAMI_PAD_P24, STEAMI_PAD_P25, STEAMI_PAD_P28 or
/// STEAMI_PAD_P29. Every release has them. Drives the pad through the expander driver the board
/// shares with SteamiButtons (Steami.mcp23009e()): no second driver on the bus.
///
/// The outputs are open-drain: write(false) sinks current to GND (25 mA at most), write(true)
/// releases the pad, which floats (or reads 1 with setInput(true) on another pad wired to it).
/// Wire a load such as an LED from 3V3 to the pad and write(false) to turn it on.
class SteamiPad {
   public:
    /// Stores the address of the board and the pad only; touches no hardware.
    explicit SteamiPad(uint8_t pad, SteamiBoard& board = Steami);

    /// False, with one message, when the expander does not answer. Idempotent.
    bool begin() { return _handle.begin(); }
    bool isAvailable() const { return _handle.isAvailable(); }
    SteamiStatus status() const { return _handle.status(); }
    const char* error() const { return _handle.error(); }
    const char* chip() const { return _handle.chip(); }

    /// Makes the pad an input, with the pull-up of the expander by default (an open pad reads 1,
    /// a pad grounded reads 0). False when unavailable, for a pad that is not one of the four, or
    /// on a bus error.
    bool setInput(bool pullup = true);

    /// Makes the pad an output, released (its latch is set to 1 first: no pulse to GND). False
    /// when unavailable, for a pad that is not one of the four, or on a bus error.
    bool setOutput();

    /// The level on the pad, 0 or 1 (an output written false reads 0, one written true floats
    /// unless something pulls it); 0 when unavailable, for a pad that is not one of the four, or
    /// on a bus error. Before reading the pad, it
    /// delivers the D-PAD changes the expander latched, so that SteamiButtons misses no tap.
    int read();

    /// Drives the pad: false sinks it to GND, true releases it. A pad that this object has not
    /// made an output becomes one, after its level is set (no glitch). False when
    /// unavailable, for a pad that is not one of the four, or on a bus error: the other pads keep
    /// their level.
    bool write(bool value);

   private:
    /// The shared expander, nullptr when unavailable or for a pad that is not one of the four.
    SteamiMCP23009E* expander();
    /// Sets the output latch of the pad, then makes it an output when this object has not. False
    /// on a bus error.
    bool drive(SteamiMCP23009E& chip, bool value);

    SteamiHandle _handle;
    uint8_t _pad;
    bool _output = false;  // this object made the pad an output
};
