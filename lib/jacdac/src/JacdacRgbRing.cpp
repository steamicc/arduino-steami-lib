// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacRgbRing.h"

#include <math.h>
#include <string.h>

namespace {

JacdacRgbRing* rings[JACDAC_MAX_DEVICES] = {};  // objects bound to a ring

uint8_t toByte(float value) {
    if (value <= 0) {
        return 0;
    }
    if (value >= 255) {
        return 255;
    }
    return static_cast<uint8_t>(lroundf(value));
}

void enlist(JacdacRgbRing* ring) {
    for (JacdacRgbRing*& slot : rings) {
        if (slot == ring) {
            return;
        }
    }
    for (JacdacRgbRing*& slot : rings) {
        if (slot == nullptr) {
            slot = ring;
            return;
        }
    }
}

bool onBus(const JacdacRgbRing* ring) {
    return ring != nullptr && ring->isOnBus();
}

void delist(JacdacRgbRing* ring) {
    for (JacdacRgbRing*& slot : rings) {
        if (slot == ring) {
            slot = nullptr;
        }
    }
}

}  // namespace

// -- service

bool JacdacLedService::setPixels(const uint8_t* data, uint8_t len) {
    return set(0x02, data, len);
}

bool JacdacLedService::setBrightness(uint8_t value) {
    return set(0x01, &value, 1);
}

bool JacdacLedService::setMaxPower(uint16_t milliamps) {
    const uint8_t payload[2] = {static_cast<uint8_t>(milliamps & 0xFF),
                                static_cast<uint8_t>(milliamps >> 8)};
    return set(0x07, payload, sizeof(payload));
}

int JacdacLedService::numPixels() {
    uint8_t reply[2];
    uint8_t len = sizeof(reply);
    if (!get(0x182, reply, len) || len < 2) {
        return 0;
    }
    return reply[0] | reply[1] << 8;
}

// -- module

bool JacdacRgbRing::isOnBus() const {
    return bound() && Jacdac.find(boundId()) != nullptr;
}

JacdacRgbRing::~JacdacRgbRing() {
    delist(this);
}

bool JacdacRgbRing::configure() {
    const int count = _led.numPixels();
    if (count == 0) {
        return false;  // no answer: asked again at the next call
    }
    _count = static_cast<uint8_t>(count < JACDAC_RING_MAX_PIXELS ? count : JACDAC_RING_MAX_PIXELS);
    const bool ok = _led.setBrightness(_brightness);
    _share = -1;  // a new or restarted ring: write the cap again
    enlist(this);
    for (JacdacRgbRing* ring : rings) {
        if (onBus(ring)) {
            ring->applyShare();
        }
    }
    return ok && _share >= 0;
}

void JacdacRgbRing::unbound() {
    delist(this);
}

void JacdacRgbRing::applyShare() {
    size_t live = 0;
    for (const JacdacRgbRing* ring : rings) {
        live += onBus(ring) ? 1 : 0;
    }
    const int32_t share = JACDAC_LED_BUDGET_MA / static_cast<int32_t>(live > 0 ? live : 1);
    if (share != _share && _led.setMaxPower(static_cast<uint16_t>(share))) {
        _share = share;  // only once acknowledged: written again otherwise
    }
}

bool JacdacRgbRing::ready() {
    if (!bind()) {
        return false;
    }
    applyShare();
    return true;
}

int JacdacRgbRing::numPixels() {
    return ready() ? _count : 0;
}

void JacdacRgbRing::fill(float red, float green, float blue) {
    if (!jacdacAllFinite({red, green, blue}) || !ready()) {
        return;
    }
    const uint8_t rgb[3] = {toByte(red), toByte(green), toByte(blue)};
    for (uint8_t i = 0; i < _count; i++) {
        memcpy(_buffer + 3 * static_cast<size_t>(i), rgb, 3);
    }
    _led.setPixels(_buffer, static_cast<uint8_t>(3 * _count));
}

void JacdacRgbRing::clear() {
    fill(0, 0, 0);
}

void JacdacRgbRing::setPixel(float i, float red, float green, float blue) {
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

void JacdacRgbRing::show() {
    if (ready()) {
        _led.setPixels(_buffer, static_cast<uint8_t>(3 * _count));
    }
}

void JacdacRgbRing::setBrightness(float percent) {
    if (!jacdacAllFinite({percent})) {
        return;
    }
    const float clamped = percent < 0 ? 0 : (percent > 100 ? 100 : percent);
    _brightness = toByte(clamped * 255 / 100);
    if (ready()) {
        _led.setBrightness(_brightness);
    }
}
