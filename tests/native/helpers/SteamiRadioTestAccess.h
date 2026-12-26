// SPDX-License-Identifier: GPL-3.0-or-later
// What the native tests change inside SteamiRadio: its random draws, and the state that a reset of
// the board clears.
#pragma once

#include <SteamiRadio.h>

class SteamiRadioTestAccess {
   public:
    /// The extra milliseconds of each scan when only listening. nullptr: the draw of the library.
    static void setJitter(uint8_t (*draw)()) {
        SteamiRadio::_draws.jitter = draw != nullptr ? draw : SteamiRadio::drawJitter;
    }
    /// The length of each turn when advertising and listening. nullptr: the draw of the library.
    static void setTurn(uint32_t (*draw)()) {
        SteamiRadio::_draws.turn = draw != nullptr ? draw : SteamiRadio::drawTurn;
    }
    /// The first message number of a start. nullptr: the draw of the library.
    static void setMsgid(uint8_t (*draw)()) {
        SteamiRadio::_draws.msgid = draw != nullptr ? draw : SteamiRadio::drawMsgid;
    }
    /// Forgets that STM32duinoBLE was started, as after a reset of the board.
    static void reset() {
        SteamiRadio::_active = nullptr;
        SteamiRadio::_bleStarted = false;
        SteamiRadio::_seed = 0;
    }
};
