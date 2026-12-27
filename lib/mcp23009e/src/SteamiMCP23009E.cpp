// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiMCP23009E.h"

bool SteamiMCP23009E::begin() {
    pinMode(_resetPin, OUTPUT);

    if (_interruptPin >= 0) {
        pinMode(_interruptPin, INPUT);
        // CHANGE: INT may be active high or low (INTPOL of MCP23009Config), and both edges land
        // here. poll() then reads in the chip which pin changed.
        attachInterrupt(
            digitalPinToInterrupt(_interruptPin), [this]() { notifyInterrupt(); }, CHANGE);
    }

    return beginChip();
}
