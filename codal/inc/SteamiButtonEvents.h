// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <SteamiButtons.h>
#include <SteamiMCP23009E.h>

#include "SteamiSampler.h"

// The events of the seven buttons: DEVICE_BUTTON_EVT_DOWN and DEVICE_BUTTON_EVT_UP, from
// DEVICE_ID_BUTTON_A, _B, _UP, _DOWN, _LEFT, _RIGHT and STEAMI_ID_BUTTON_MENU. As every object that
// sends events, it is global or static.
//
// Do not make a codal::Button on the same pins. A program that uses these events does not need a
// SteamiButtons: a second reader of the D-PAD may take a tap before this one sees it.
class SteamiButtonEvents : public SteamiSampler {
   public:
    explicit SteamiButtonEvents(SteamiBoard& board = Steami)
        : SteamiSampler(MCP23009_I2C_ADDR), _buttons(board) {}

    // Looks at the buttons every `periodMs`. It starts them itself. Gives DEVICE_OK or a CODAL
    // error.
    int startEvents(uint32_t periodMs = 20);

   private:
    void measure() override;

    SteamiButtons _buttons;
};
