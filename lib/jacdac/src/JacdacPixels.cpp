// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacPixels.h"

#include <math.h>
#include <string.h>

namespace {

constexpr uint16_t REG_BRIGHTNESS = 0x01;
constexpr uint16_t REG_MAX_POWER = 0x07;

JacdacPixels* lights[JACDAC_MAX_DEVICES] = {};  // objects bound to a ring or a strip

uint8_t toByte(float value) {
    if (value <= 0) {
        return 0;
    }
    if (value >= 255) {
        return 255;
    }
    return static_cast<uint8_t>(lroundf(value));
}

void enlist(JacdacPixels* light) {
    for (JacdacPixels*& slot : lights) {
        if (slot == light) {
            return;
        }
    }
    for (JacdacPixels*& slot : lights) {
        if (slot == nullptr) {
            slot = light;
            return;
        }
    }
}

bool onBus(const JacdacPixels* light) {
    return light != nullptr && light->isOnBus();
}

void delist(JacdacPixels* light) {
    for (JacdacPixels*& slot : lights) {
        if (slot == light) {
            slot = nullptr;
        }
    }
}

}  // namespace

// -- service

bool JacdacPixelService::setBrightness(uint8_t value) {
    return set(REG_BRIGHTNESS, &value, 1);
}

bool JacdacPixelService::setMaxPower(uint16_t milliamps) {
    const uint8_t payload[2] = {static_cast<uint8_t>(milliamps & 0xFF),
                                static_cast<uint8_t>(milliamps >> 8)};
    return set(REG_MAX_POWER, payload, sizeof(payload));
}

// -- module

bool JacdacPixels::isOnBus() const {
    return bound() && Jacdac.find(boundId()) != nullptr;
}

JacdacPixels::~JacdacPixels() {
    delist(this);
}

bool JacdacPixels::configure() {
    const int count = _leds.numPixels();
    if (count == 0) {
        return false;  // no answer: asked again at the next call
    }
    _count = static_cast<uint8_t>(count < _maxPixels ? count : _maxPixels);
    const bool ok = _leds.setBrightness(_brightness);
    _share = -1;  // a new or restarted light: write the cap again
    enlist(this);
    for (JacdacPixels* light : lights) {
        if (onBus(light)) {
            light->applyShare();
        }
    }
    return ok && _share >= 0;
}

void JacdacPixels::unbound() {
    delist(this);
}

void JacdacPixels::applyShare() {
    // The budget is shared between the modules, not the objects: two objects of the same ring
    // count once.
    size_t live = 0;
    for (size_t i = 0; i < JACDAC_MAX_DEVICES; i++) {
        if (!onBus(lights[i])) {
            continue;
        }
        bool counted = false;
        for (size_t j = 0; j < i && !counted; j++) {
            counted = onBus(lights[j]) &&
                      memcmp(lights[j]->boundId(), lights[i]->boundId(), JACDAC_ID_SIZE) == 0;
        }
        live += counted ? 0 : 1;
    }
    const int32_t share = JACDAC_LED_BUDGET_MA / static_cast<int32_t>(live > 0 ? live : 1);
    if (share != _share && _leds.setMaxPower(static_cast<uint16_t>(share))) {
        _share = share;  // only once acknowledged: written again otherwise
    }
}

bool JacdacPixels::ready() {
    if (!bind()) {
        return false;
    }
    applyShare();
    return true;
}

int JacdacPixels::numPixels() {
    return ready() ? _count : 0;
}

void JacdacPixels::fill(float red, float green, float blue) {
    if (!jacdacAllFinite({red, green, blue}) || !ready()) {
        return;
    }
    const uint8_t rgb[3] = {toByte(red), toByte(green), toByte(blue)};
    for (uint8_t i = 0; i < _count; i++) {
        memcpy(_buffer + 3 * static_cast<size_t>(i), rgb, 3);
    }
    _leds.setPixels(_buffer, static_cast<uint8_t>(3 * _count));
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
    if (ready()) {
        _leds.setPixels(_buffer, static_cast<uint8_t>(3 * _count));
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
