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

// The reading loop of the traffic and frame shape scenarios: `reads` reads, 60 ms apart (over
// 50 ms: no reply reused).
void readingLoop(int reads = 20, HardwareTimer* load = nullptr) {
    JacdacRotaryButton knob;
    knob.isConnected();
    sync("start");
    delay(300);
    if (load != nullptr) {
        load->resume();
    }
    for (int i = 0; i < reads; i++) {
        knob.position();
        delay(60);
    }
    if (load != nullptr) {
        load->pause();
    }
    sync("end");
    delay(300);
}

// What an interrupt handler of a sketch can cost: 150 us about every millisecond, at the
// priority of tone() and of the servos. The period is not a whole number of milliseconds: the
// reads start on a tick of delay(), and the handler must fall anywhere in a frame.
constexpr uint32_t LOAD_PERIOD_US = 937;
constexpr uint32_t LOAD_US = 150;
constexpr int LOAD_READS = 300;
constexpr int FRAME_PAIRS = 100;
volatile uint32_t loadCount = 0;

void holdTheProcessor() {
    loadCount = loadCount + 1;
    delayMicroseconds(LOAD_US);
}

}  // namespace

void scenarioTraffic(const char*, Json& out) {
    readingLoop();
    out.boolean(true);
}

void scenarioFrameShape(const char*, Json& out) {
    readingLoop();
    out.boolean(true);
}

void scenarioFrameShapeUnderInterrupts(const char*, Json& out) {
    HardwareTimer load(TIM2);
    load.setOverflow(LOAD_PERIOD_US, MICROSEC_FORMAT);
    load.attachInterrupt(holdTheProcessor);
    readingLoop(LOAD_READS, &load);
    out.integer(loadCount);  // how many times the handler ran
}

// Two frames in a row, 100 times: real modules restart when a frame starts less than 1 ms
// after the end of another one, so the bus keeps them apart. The emulator measures the time
// between two command frames of the board and tells the smallest one.
void scenarioFramesInARow(const char*, Json& out) {
    JacdacRotaryButton knob;
    knob.isConnected();
    // Not a fixed wait: every frame is counted, so the PC must have cleared the counters of
    // the emulator before the first one, however busy it is.
    if (!syncAndWait("start")) {
        out.null();
        return;
    }
    for (int i = 0; i < FRAME_PAIRS; i++) {
        knob.identify();
        knob.identify();
        delay(20);
    }
    sync("end");
    delay(300);
    out.integer(FRAME_PAIRS);
}
