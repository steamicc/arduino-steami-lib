// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiLed.h"

SteamiLed::SteamiLed() = default;

void SteamiLed::write(Color c, bool lit) {
    if (c >= COUNT) {
        return;
    }
    if (!_ready) {
        _ready = true;
        beginPins();
    }
    writePin(c, lit);
}

void SteamiLed::on(Color c) {
    write(c, true);
}

void SteamiLed::off() {
    write(RED, false);
    write(GREEN, false);
    write(BLUE, false);
}

void SteamiLed::off(Color c) {
    write(c, false);
}

void SteamiLed::toggle(Color c) {
    if (c < COUNT) {
        write(c, !isLit(c));
    }
}
