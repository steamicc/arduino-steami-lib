// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacPixels.h"

#include <math.h>
#include <string.h>

namespace {

constexpr uint16_t REG_BRIGHTNESS = 0x01;
constexpr uint16_t REG_MAX_POWER = 0x07;

// The rings and strips that got an object and are still on the bus: one share each, whatever
// the objects. A light whose object was destroyed may stay lit, so it stays counted.
struct Light {
    uint8_t id[JACDAC_ID_SIZE];
    uint32_t serviceClass;  // of its LEDs: a device that lost it is not a light any more
    bool used;
    int16_t cap;  // max_power last acknowledged, -1 before
};

Light lights[JACDAC_MAX_DEVICES] = {};
uint8_t attaches = 0;  // of the bus the lights were noted on

// A bus attached again forgot its devices: the lights noted before are not on it.
void forgetOnNewBus() {
    if (attaches != Jacdac.attachCount()) {
        attaches = Jacdac.attachCount();
        memset(lights, 0, sizeof(lights));
    }
}

Light* lightOf(const uint8_t id[JACDAC_ID_SIZE]) {
    for (Light& light : lights) {
        if (light.used && memcmp(light.id, id, JACDAC_ID_SIZE) == 0) {
            return &light;
        }
    }
    return nullptr;
}

uint8_t toByte(float value) {
    if (value <= 0) {
        return 0;
    }
    if (value >= 255) {
        return 255;
    }
    return static_cast<uint8_t>(lroundf(value));
}

// Drops the lights that left the bus and returns how many stay.
size_t prune() {
    forgetOnNewBus();
    size_t live = 0;
    for (Light& light : lights) {
        const JacdacDevice* d = light.used ? Jacdac.find(light.id) : nullptr;
        if (d == nullptr || d->index(light.serviceClass) < 0) {
            // Gone: an object that went to another light leaves nothing. Or restarted with
            // another firmware, without its LEDs.
            light.used = false;
        }
        live += light.used ? 1 : 0;
    }
    return live;
}

// A new or restarted light: its cap is written again.
void enlist(const uint8_t id[JACDAC_ID_SIZE], uint32_t serviceClass) {
    prune();  // first: the lights gone must not keep the place of this one
    Light* light = lightOf(id);
    for (size_t k = 0; light == nullptr && k < JACDAC_MAX_DEVICES; k++) {
        if (!lights[k].used) {
            light = &lights[k];
        }
    }
    if (light == nullptr) {
        // Table full. Not with the lights gone just dropped: it has a place for each device
        // the bus holds, and this light is one of them. Were it to happen, the light would not
        // be counted nor capped, and configure() would fail and try again at each call.
        return;
    }
    memcpy(light->id, id, JACDAC_ID_SIZE);
    light->serviceClass = serviceClass;
    light->used = true;
    light->cap = -1;
}

// Gives each light on the bus its part of the budget.
void share() {
    const size_t live = prune();
    const int16_t part = static_cast<int16_t>(JACDAC_LED_BUDGET_MA / (live > 0 ? live : 1));
    const uint8_t payload[2] = {static_cast<uint8_t>(part & 0xFF), static_cast<uint8_t>(part >> 8)};
    for (Light& light : lights) {
        if (!light.used || light.cap == part) {
            continue;
        }
        const JacdacDevice* d = Jacdac.find(light.id);  // again: a set() above reads the bus
        const int index = d != nullptr ? d->index(light.serviceClass) : -1;
        if (index >= 0 &&
            Jacdac.set(*d, static_cast<uint8_t>(index), REG_MAX_POWER, payload, sizeof(payload))) {
            light.cap = part;  // only once acknowledged: written again otherwise
        }
    }
}

}  // namespace

// -- service

bool JacdacPixelService::setBrightness(uint8_t value) {
    return set(REG_BRIGHTNESS, &value, 1);
}

// -- module

bool JacdacPixels::configure() {
    const int count = _leds.numPixels();
    if (count == 0) {
        return false;  // no answer: asked again at the next call
    }
    _count = static_cast<uint8_t>(count < _maxPixels ? count : _maxPixels);
    const bool ok = _leds.setBrightness(_brightness);
    enlist(boundId(), _leds.serviceClass());
    share();
    const Light* light = lightOf(boundId());
    if (!ok || light == nullptr || light->cap < 0) {
        return false;
    }
    if (!_shown || _sending) {
        return true;
    }
    // A module that restarted is dark: the image shown, once its current is capped.
    return _leds.setPixels(_buffer + 3 * static_cast<size_t>(_maxPixels),
                           static_cast<uint8_t>(3 * _count));
}

// Shows the buffer and keeps a copy of it, the image a restarted module gets again.
void JacdacPixels::send() {
    uint8_t* shown = _buffer + 3 * static_cast<size_t>(_maxPixels);
    const size_t len = 3 * static_cast<size_t>(_count);
    memcpy(shown, _buffer, len);
    memset(shown + len, 0, 3 * static_cast<size_t>(_maxPixels) - len);
    _shown = true;
    _leds.setPixels(_buffer, static_cast<uint8_t>(len));
}

bool JacdacPixels::ready() {
    if (!bind()) {
        return false;
    }
    share();
    return true;
}

int JacdacPixels::numPixels() {
    return ready() ? _count : 0;
}

void JacdacPixels::fill(float red, float green, float blue) {
    if (!jacdacAllFinite({red, green, blue})) {
        return;
    }
    _sending = true;  // a module that restarted gets this image, not the one before first
    const bool ok = ready();
    _sending = false;
    if (!ok) {
        return;
    }
    const uint8_t rgb[3] = {toByte(red), toByte(green), toByte(blue)};
    for (uint8_t i = 0; i < _count; i++) {
        memcpy(_buffer + 3 * static_cast<size_t>(i), rgb, 3);
    }
    send();
}

void JacdacPixels::clear() {
    fill(0, 0, 0);
}

void JacdacPixels::setPixel(float i, float red, float green, float blue) {
    if (!jacdacAllFinite({i, red, green, blue}) || !ready()) {
        return;
    }
    const long pixel = static_cast<long>(i);  // a float from a computation picks the pixel below
    if (pixel < 0 || pixel >= _count) {
        return;
    }
    uint8_t* p = _buffer + 3 * static_cast<size_t>(pixel);
    p[0] = toByte(red);
    p[1] = toByte(green);
    p[2] = toByte(blue);
}

void JacdacPixels::show() {
    _sending = true;
    const bool ok = ready();
    _sending = false;
    if (ok) {
        send();
    }
}

void JacdacPixels::setBrightness(float percent) {
    if (!jacdacAllFinite({percent})) {
        return;
    }
    const float clamped = percent < 0 ? 0 : (percent > 100 ? 100 : percent);
    _brightness = toByte(clamped * 255 / 100);
    if (ready()) {
        _leds.setBrightness(_brightness);
    }
}
