// SPDX-License-Identifier: GPL-3.0-or-later
// choose(): bind a button or a slider object to the module the student touches.

#include <string.h>

#include "JacdacModule.h"

namespace {

constexpr uint32_t BUTTON_CLASS = 0x1473A263;
constexpr uint8_t EVENT_DOWN = 0x01;
constexpr uint32_t REMIND_MS = 5000;
constexpr uint32_t STEP_MS = 100;

// Reading change that is a gesture: a click of the encoder, 10 % of the slider.
struct Move {
    uint32_t serviceClass;
    uint32_t step;
};
constexpr Move MOVES[] = {{0x10FA29C9, 1}, {0x1F274746, 6554}};

struct Reading {
    uint8_t index;
    uint32_t step;
    int64_t value;
    bool known;
};

struct Choice {
    bool picked;
    uint8_t id[JACDAC_ID_SIZE];
};

struct Watch {
    Choice* choice;
    Reading readings[JACDAC_MAX_SERVICES];
    bool used;
    bool hasKey;  // listens to its button
    uint8_t keyIndex;
    uint8_t readingCount;
    uint16_t generation;  // of the device when its readings were taken
    uint8_t id[JACDAC_ID_SIZE];
};

// Number of the last chosen object of each class: -1, -2...
struct Numbers {
    const char* kind;
    int last;
};
Numbers numbers[JACDAC_MAX_HOLDERS] = {};

int nextNumber(const char* kind) {
    for (Numbers& n : numbers) {
        if (n.kind != nullptr && strcmp(n.kind, kind) == 0) {
            return --n.last;
        }
    }
    for (Numbers& n : numbers) {
        if (n.kind == nullptr) {
            n.kind = kind;
            n.last = -1;
            return -1;
        }
    }
    return -1;
}

bool readingOf(const JacdacDevice& d, uint8_t index, int64_t& value) {
    uint8_t reply[4];
    uint8_t len = sizeof(reply);
    if (!Jacdac.get(d, index, JACDAC_REG_READING, reply, len) || len == 0) {
        return false;
    }
    value = 0;
    for (uint8_t i = 0; i < len; i++) {
        value |= static_cast<int64_t>(reply[i]) << (8 * i);
    }
    return true;
}

void onPress(void* ctx, uint8_t code, const uint8_t*, uint8_t) {
    Watch* w = static_cast<Watch*>(ctx);
    if (code == EVENT_DOWN && !w->choice->picked) {
        w->choice->picked = true;
        memcpy(w->choice->id, w->id, JACDAC_ID_SIZE);
    }
}

bool moved(const JacdacDevice& d, Watch& w) {
    for (uint8_t i = 0; i < w.readingCount; i++) {
        Reading& r = w.readings[i];
        int64_t value = 0;
        if (!readingOf(d, r.index, value)) {
            continue;
        }
        if (!r.known) {
            r.value = value;
            r.known = true;
        } else if ((value > r.value ? value - r.value : r.value - value) >= r.step) {
            return true;
        }
    }
    return false;
}

}  // namespace

bool JacdacModule::chooseByGesture(const char* text, uint32_t timeoutMs) {
    JacdacBus::Guard guard(Jacdac);
    if (!Jacdac.started()) {
        Jacdac.start();
    }
    Jacdac.release(*this);  // chosen again: give the current module back, even unplugged
    forgetWrites();         // and nothing of this object is written to it any more
    if (_bound) {
        _bound = false;
        unbound();
    }
    Jacdac.log(text);
    _number = nextNumber(_className);
    _boundOnce = true;  // never a pick by number, no J02
    _unmatchable = false;

    Watch watched[JACDAC_MAX_DEVICES] = {};
    Choice choice = {};
    const uint32_t start = millis();
    uint32_t quiet = start;
    while (!choice.picked) {
        Jacdac.poll();
        Jacdac.keepAnnouncing();  // a button is only listened to: no other frame goes out
        const uint32_t now = millis();
        // Copied first: reading the modules polls, and the table may change meanwhile.
        uint8_t freeIds[JACDAC_MAX_DEVICES][JACDAC_ID_SIZE];
        size_t freeCount = 0;
        for (size_t i = 0; i < Jacdac.deviceCount(); i++) {
            const JacdacDevice& d = Jacdac.device(i);
            if (matches(d) && !Jacdac.held(d.id)) {
                memcpy(freeIds[freeCount++], d.id, JACDAC_ID_SIZE);
            }
        }
        if (freeCount > 0) {
            quiet = now;
        } else if (now - quiet >= REMIND_MS) {
            quiet = now;
            Jacdac.say(_name, "no free one on the Jacdac bus", "J04");
        }
        for (size_t f = 0; f < freeCount && !choice.picked; f++) {
            const JacdacDevice* d = Jacdac.find(freeIds[f]);
            if (d == nullptr) {
                continue;
            }
            Watch* w = nullptr;
            for (Watch& candidate : watched) {
                if (candidate.used && memcmp(candidate.id, d->id, JACDAC_ID_SIZE) == 0) {
                    w = &candidate;
                }
            }
            if (w != nullptr) {
                if (w->generation != d->generation) {
                    // It restarted: an encoder counts from 0 again, which is no gesture.
                    w->generation = d->generation;
                    for (uint8_t i = 0; i < w->readingCount; i++) {
                        w->readings[i].known = false;
                    }
                }
                if (moved(*d, *w)) {
                    // Reading polls: a restart heard meanwhile is seen at the next pass.
                    const JacdacDevice* after = Jacdac.find(w->id);
                    if (after != nullptr && after->generation == w->generation) {
                        choice.picked = true;
                        memcpy(choice.id, w->id, JACDAC_ID_SIZE);
                    }
                }
                continue;
            }
            for (Watch& slot : watched) {
                if (!slot.used) {
                    w = &slot;
                    break;
                }
            }
            if (w == nullptr) {
                continue;
            }
            w->used = true;
            w->generation = d->generation;
            memcpy(w->id, d->id, JACDAC_ID_SIZE);
            w->choice = &choice;
            for (uint8_t i = 0; i < _count; i++) {
                const uint32_t cls = _services[i]->serviceClass();
                const int index = d->index(cls);
                if (cls == BUTTON_CLASS) {
                    w->hasKey = Jacdac.subscribe(w->id, static_cast<uint8_t>(index), onPress, w);
                    w->keyIndex = static_cast<uint8_t>(index);
                    continue;
                }
                for (const Move& m : MOVES) {
                    if (m.serviceClass == cls) {
                        Reading& r = w->readings[w->readingCount++];
                        r.index = static_cast<uint8_t>(index);
                        r.step = m.step;
                        r.known = false;
                    }
                }
            }
            const JacdacDevice* fresh = Jacdac.find(w->id);
            if (fresh != nullptr) {
                moved(*fresh, *w);  // the first readings, to compare later
            }
        }
        if (choice.picked || (timeoutMs != 0 && now - start >= timeoutMs)) {
            break;
        }
        delay(STEP_MS);
    }

    // The temporary listeners go; their counters are kept for the chosen object.
    bool known[JACDAC_MAX_DEVICES] = {};
    uint8_t counters[JACDAC_MAX_DEVICES] = {};
    for (size_t k = 0; k < JACDAC_MAX_DEVICES; k++) {
        Watch& w = watched[k];
        if (w.used && w.hasKey) {
            known[k] = Jacdac.counter(w.id, w.keyIndex, counters[k]);
            Jacdac.unsubscribe(w.id, w.keyIndex, &w);
        }
    }
    if (!choice.picked) {
        _unmatchable = true;  // timed out: stays missing
        return false;
    }
    Jacdac.hold(choice.id, _className, _number);
    bind();
    if (!_holding) {  // gone since its choice: hold() kept it for nobody
        Jacdac.release(*this);
    }
    for (size_t k = 0; k < JACDAC_MAX_DEVICES; k++) {  // late repeats of the choosing press
        if (known[k]) {
            Jacdac.setCounter(watched[k].id, watched[k].keyIndex, counters[k]);
        }
    }
    return true;
}
