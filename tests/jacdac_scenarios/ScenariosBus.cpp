// SPDX-License-Identifier: GPL-3.0-or-later
// Scenarios that read the bus itself.
#include "Scenarios.h"

// The ids of every device on the line after 1.2 s (LINE_SCAN of the MicroPython suite): the
// PC fails the run if one is not the emulator's.
void scenarioLineScan(const char*, Json& out) {
    startBus();
    delay(1200);
    out.beginArray();
    for (size_t i = 0; i < Jacdac.deviceCount(); i++) {
        jsonId(out, Jacdac.device(i).id);
    }
    out.endArray();
}
