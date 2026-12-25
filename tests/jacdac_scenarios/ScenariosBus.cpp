// SPDX-License-Identifier: GPL-3.0-or-later
// Scenarios that read the bus itself.
#include "Scenarios.h"

// The ids of every device on the line after 1.2 s (LINE_SCAN of the MicroPython suite): the
// PC fails the run if one is not the emulator's.
void scenarioLineScan(const char*, Json& out) {
    startBus();
    delay(1200);
    Jacdac.poll();  // the background only reads the line on a DMA ring interrupt
    out.beginArray();
    JacdacBus::Guard guard(Jacdac);  // keeps pollFromIsr() from moving the table meanwhile
    for (size_t i = 0; i < Jacdac.deviceCount(); i++) {
        jsonId(out, Jacdac.device(i).id);
    }
    out.endArray();
}

void scenarioRestartClicks(const char*, Json& out) {
    JacdacKeycapButton button;
    button.isConnected();
    sync("click one");
    delay(1000);
    const int before = button.getPresses();
    sync("restart");
    delay(900);
    button.isConnected();  // sees the restart, subscribes again
    delay(100);
    sync("click two");
    delay(1000);
    const int after = button.getPresses();
    out.beginArray().integer(before).integer(after).endArray();
}

namespace {

// The reading loop of the traffic and frame shape scenarios: 20 reads, 60 ms apart (over
// 50 ms: no reply reused).
void readingLoop(Json& out) {
    JacdacRotaryButton knob;
    knob.isConnected();
    sync("start");
    delay(300);
    for (int i = 0; i < 20; i++) {
        knob.position();
        delay(60);
    }
    sync("end");
    delay(300);
    out.boolean(true);
}

}  // namespace

void scenarioTraffic(const char*, Json& out) {
    readingLoop(out);
}

void scenarioFrameShape(const char*, Json& out) {
    readingLoop(out);
}
