// SPDX-License-Identifier: GPL-3.0-or-later
// Shared set-up of the Jacdac module suites: the global bus on a fake line, started, with the
// coded messages captured.
#pragma once

#include <string>

#include "JacdacBus.h"
#include "fake_jacdac_line.h"

inline std::string& jacdacLogged() {
    static std::string logged;
    return logged;
}

inline void jacdacCapture(const char* line) {
    jacdacLogged() += line;
    jacdacLogged() += "\n";
}

/// Starts the global bus on `line` and clears the captured messages.
inline void jacdacFresh(FakeJacdacLine& line) {
    Jacdac.attach(line);
    Jacdac.setLogger(jacdacCapture);
    Jacdac.start();
    jacdacLogged().clear();
}
