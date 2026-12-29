// SPDX-License-Identifier: GPL-3.0-or-later
// Scenarios of the RGB ring. The MicroPython `finally` that switches the rings off is the end
// of each body: no exception can skip it here.
#include "Scenarios.h"

void scenarioRing(const char*, Json& out) {
    JacdacRgbRing ring(0);
    ring.fill(0, 0, 255);
    delay(500);
    const int count = ring.numPixels();
    sync("one");
    delay(1000);
    JacdacRgbRing other(1);
    other.fill(0, 255, 0);
    delay(500);
    sync("two");
    delay(1000);
    out.integer(count);
    ring.clear();
    other.clear();
    delay(300);
}

void scenarioRestartedRing(const char*, Json& out) {
    JacdacRgbRing ring;
    ring.fill(255, 0, 0);
    delay(300);
    sync("restart");
    delay(900);
    const int count = ring.numPixels();  // sees the restart, writes its configuration again
    delay(300);
    sync("check");
    delay(500);
    out.integer(count);
    ring.clear();
    delay(300);
}

// No method of the ring is called between the restart and the check: the bus writes the
// settings and the image again by itself.
void scenarioRestartedRingWithoutACall(const char*, Json& out) {
    JacdacRgbRing ring;
    ring.fill(255, 0, 0);
    const int count = ring.numPixels();
    delay(300);
    sync("restart");
    delay(2500);  // the announce is read within 0.5 s, then three frames 50 ms apart
    sync("check");
    delay(500);
    out.integer(count);
    ring.clear();
    delay(300);
}

void scenarioMuteAck(const char* arg, Json& out) {
    uint8_t id[JACDAC_ID_SIZE];
    if (!parseId(arg, id)) {
        out.null();
        return;
    }
    JacdacRgbRing ring;
    ring.numPixels();  // bound and configured
    startBus();
    const JacdacDevice* dev = deviceById(id);
    const int index = dev != nullptr ? dev->index(0x1609D4F0) : -1;
    if (index < 0) {
        out.null();
        ring.clear();
        delay(300);
        return;
    }
    sync("mute");
    delay(300);
    const uint8_t dim = 100;
    dev = deviceById(id);
    bool failed;
    bool marked;
    {
        // The mark is read in the same step as the set: an announce read in between (by a
        // poll() here or in the background) would clear it, as the library intends.
        JacdacBus::Guard guard(Jacdac);
        failed = dev != nullptr && Jacdac.set(*dev, index, 0x01, &dim, 1);
        dev = Jacdac.find(id);
        marked = dev != nullptr && dev->mute;
    }
    sync("normal");
    delay(1000);
    const uint8_t normal = 26;
    dev = deviceById(id);
    const bool again = dev != nullptr && Jacdac.set(*dev, index, 0x01, &normal, 1);
    out.beginObject();
    out.key("failed").boolean(failed).key("marked").boolean(marked).key("again").boolean(again);
    out.endObject();
    ring.clear();
    delay(300);
}
