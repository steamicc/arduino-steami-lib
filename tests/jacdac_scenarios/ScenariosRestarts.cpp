// SPDX-License-Identifier: GPL-3.0-or-later
// Scenarios of a restart as a real module makes it: announced some time after the start, or
// twice in a row with the same counter. The emulator plays them with `restart <id> <ms>` and
// with a second `restart` sent before the next announce
// (https://github.com/steamicc/arduino-steami-lib/issues/783). No MicroPython twin at 801b460.
#include <math.h>

#include "Scenarios.h"

namespace {

constexpr size_t COUNTERS_MAX = 40;

// What the bus knows of one module, sampled by the scenario: `generation` changes each time
// its entry is made again, which is what "taken for a restart" means in the library, and
// `counters` lists the restart counters read in its announces, one entry each time the counter
// or the entry changed.
struct Watched {
    uint8_t id[JACDAC_ID_SIZE] = {};
    bool seen = false;
    uint16_t firstGeneration = 0;
    uint16_t generation = 0;
    uint8_t restarts = 0;
    uint8_t counters[COUNTERS_MAX] = {};
    size_t count = 0;
    int skipped = 0;  // counters that did not fit
    int missing = 0;  // samples without the device in the table
};

void push(Watched& w, uint8_t counter) {
    if (w.count < COUNTERS_MAX) {
        w.counters[w.count++] = counter;
    } else {
        w.skipped++;
    }
}

// Reads the table of the bus, without reading the line: the scenario chooses who reads it.
void sample(Watched& w) {
    JacdacBus::Guard guard(Jacdac);  // keeps the background from moving the table meanwhile
    const JacdacDevice* d = Jacdac.find(w.id);
    if (d == nullptr) {
        w.missing++;
        return;
    }
    if (!w.seen) {
        w.seen = true;
        w.firstGeneration = d->generation;
        push(w, d->restarts);
    } else if (d->generation != w.generation || d->restarts != w.restarts) {
        push(w, d->restarts);
    }
    w.generation = d->generation;
    w.restarts = d->restarts;
}

void jsonWatched(Json& out, const Watched& w) {
    out.beginObject();
    // The generation is one count for the whole bus: with one module on the line, the number of
    // times its entry was made again, even twice between two samples.
    out.key("generation_delta").integer(static_cast<uint16_t>(w.generation - w.firstGeneration));
    out.key("counters").beginArray();
    for (size_t i = 0; i < w.count; i++) {
        out.integer(w.counters[i]);
    }
    out.endArray();
    out.key("skipped").integer(w.skipped).key("missing").integer(w.missing);
    out.endObject();
}

// The time a module restarted twice is left alone: a replay held back 2 s by the one before
// has ended. The sketch reads the line every 10 ms, so the first announce is read at once and
// its replay has ended before the second restart, whatever the phase of the board's own
// announce; it calls no method of the module.
void watchTwoRestarts(Watched& w) {
    constexpr uint32_t AFTER_MS = 3500;
    const uint32_t began = millis();
    while (millis() - began < AFTER_MS) {
        Jacdac.poll();
        sample(w);
        delay(10);
    }
}

}  // namespace

// One click, then the PC restarts the button at "restart", its announce held back, and clicks
// it before that announce. The sketch calls nothing from there until 1.5 s after the PC
// answered: the background alone hears the press, the release, then the announce.
void scenarioPressBeforeAnnounce(const char*, Json& out) {
    JacdacKeycapButton button;
    button.isConnected();
    Watched w;
    if (!parseId(button.deviceId().c_str(), w.id)) {
        out.null();
        return;
    }
    sync("click");
    delay(1000);
    const int before = button.getPresses();
    button.wasReleased();
    sample(w);
    if (!syncAndWait("restart")) {
        out.null();
        return;
    }
    delay(1500);
    sample(w);  // before any call: what the background alone made of the announce
    const int after = button.getPresses();
    const bool released = button.wasReleased();
    out.beginObject();
    out.key("before").integer(before).key("after").integer(after);
    out.key("released").boolean(released).key("bus");
    jsonWatched(out, w);
    out.endObject();
}

// A ring lit by fill(), then two restarts 350 ms apart which the PC sends at "restart": the
// module announces the counter 1 twice.
void scenarioRingSameCounter(const char*, Json& out) {
    JacdacRgbRing ring;
    ring.fill(255, 0, 0);
    const int count = ring.numPixels();
    Watched w;
    if (!parseId(ring.deviceId().c_str(), w.id)) {
        out.null();
        return;
    }
    delay(300);
    sample(w);
    if (!syncAndWait("restart")) {
        out.null();
        return;
    }
    watchTwoRestarts(w);
    sync("check");
    delay(500);
    out.beginObject().key("count").integer(count).key("bus");
    jsonWatched(out, w);
    out.endObject();
    ring.clear();
    delay(300);
}

// The same with one output of the servo: the bus must write the angle, then switch the output
// on, after each restart.
void scenarioServoSameCounter(const char*, Json& out) {
    JacdacServo servo(0, 1);
    servo.setAngle(45);
    Watched w;
    if (!parseId(servo.deviceId().c_str(), w.id)) {
        out.null();
        return;
    }
    delay(300);
    sample(w);
    if (!syncAndWait("restart")) {
        out.null();
        return;
    }
    watchTwoRestarts(w);
    sync("check");
    delay(500);
    out.beginObject().key("bus");
    jsonWatched(out, w);
    out.endObject();
}

// 90 readings of the distance 100 ms apart; "SYNC restart" is printed four times, 2 s apart,
// and the PC restarts the sensor each time, its announce held back: asleep again, it answers 0
// until the reading that wakes it.
void scenarioUltrasonicBeforeAnnounce(const char*, Json& out) {
    constexpr int READS = 90;
    constexpr int RESTART_EVERY = 20;  // readings between two restarts
    constexpr int RESTART_FIRST = 10;  // four restarts in 90 readings
    JacdacUltrasonicSensor sonar;
    const float first = sonar.distance();  // wakes it
    Watched w;
    if (!parseId(sonar.deviceId().c_str(), w.id)) {
        out.null();
        return;
    }
    sample(w);
    int zeros = 0;
    int nans = 0;
    float low = NAN;  // of the readings that are neither 0 nor NAN
    float high = NAN;
    for (int i = 0; i < READS; i++) {
        if (i % RESTART_EVERY == RESTART_FIRST) {
            sync("restart");
        }
        const float value = sonar.distance();
        if (isnan(value)) {
            nans++;
        } else if (value == 0) {
            zeros++;
        } else {
            low = isnan(low) || value < low ? value : low;
            high = isnan(high) || value > high ? value : high;
        }
        sample(w);
        delay(100);
    }
    out.beginObject().key("first");
    jsonPercent(out, first);
    out.key("readings").beginObject();
    out.key("reads").integer(READS).key("zeros").integer(zeros).key("nans").integer(nans);
    out.key("low");
    jsonPercent(out, low);
    out.key("high");
    jsonPercent(out, high);
    out.endObject().key("bus");
    jsonWatched(out, w);
    out.endObject();
}
