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
    uint8_t index;  // of that service when the light was noted: the bus keeps its writes there
    bool used;
    // The brightness asked last for this light, by any of its objects: the bus reads it here
    // when it writes to the light again, whichever object holds its image.
    uint8_t brightness;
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

// The share of each light, as written to register max_power: the bus sends it again from here to
// a light that restarted, so it is always the present share.
uint8_t sharePayload[2] = {JACDAC_LED_BUDGET_MA & 0xFF, JACDAC_LED_BUDGET_MA >> 8};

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
            // The others take its part: back, it must not be lit in the background with the cap
            // of that moment. Its object shares the budget again at its next call.
            // Only a light gone: for one that changed kind, the bus drops the state itself, and
            // what it keeps at that index may already be for the new service.
            if (light.used && d == nullptr) {
                Jacdac.dropState(light.id, light.index);
            }
            light.used = false;
        }
        live += light.used ? 1 : 0;
    }
    return live;
}

// A new or restarted light: its cap is written again.
void enlist(const uint8_t id[JACDAC_ID_SIZE], uint32_t serviceClass, uint8_t index) {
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
    light->index = index;
    light->used = true;
    light->cap = -1;
}

// Gives each light on the bus its part of the budget.
void share() {
    const size_t live = prune();
    const int16_t part = static_cast<int16_t>(JACDAC_LED_BUDGET_MA / (live > 0 ? live : 1));
    sharePayload[0] = static_cast<uint8_t>(part & 0xFF);
    sharePayload[1] = static_cast<uint8_t>(part >> 8);
    for (Light& light : lights) {
        if (!light.used || light.cap == part) {
            continue;
        }
        const JacdacDevice* d = Jacdac.find(light.id);  // again: a set() above reads the bus
        const int index = d != nullptr ? d->index(light.serviceClass) : -1;
        if (index >= 0 && Jacdac.set(*d, static_cast<uint8_t>(index), REG_MAX_POWER, sharePayload,
                                     sizeof(sharePayload))) {
            light.cap = part;  // only once acknowledged: written again otherwise
        }
    }
}

}  // namespace

// -- service

bool JacdacPixelService::setBrightness(uint8_t value) {
    return set(REG_BRIGHTNESS, &value, 1);
}

bool JacdacPixelService::showPacked(const uint8_t* payload, uint8_t len) {
    const uint16_t command = pixelsCommand();
    return (command & 0xF000) == JACDAC_SET ? set(command & 0x0FFF, payload, len)
                                            : ackedCommand(command, payload, len);
}

// -- module

// What the bus sends again by itself to this module when it restarts: the same writes as
// configure(), in the same order, without their answers. The image only if it was made for the
// number of LEDs of this module, and if no other object changed it since.
void JacdacPixels::keepState(bool written, bool whole) {
    const Light* light = lightOf(boundId());
    _writes[1] = {light != nullptr ? &light->brightness : &_brightness, JACDAC_SET | REG_BRIGHTNESS,
                  1};
    _writes[2] = {sharePayload, JACDAC_SET | REG_MAX_POWER, sizeof(sharePayload)};
    _writes[3] = {shown(), _leds.pixelsCommand(),
                  static_cast<uint8_t>(_shown != 0 && _shown == _count ? _shownLen : 0)};
    Jacdac.keepState(_state, boundId(), _leds.index(), _leds.serviceClass(), _writes, 4, written,
                     whole);
}

// Bound to another module than the one the state was kept for: nothing of it is written to the
// old one any more, nor its first write to the new one.
void JacdacPixels::leaveOldModule() {
    if (!_state.wasFor(boundId())) {
        Jacdac.dropState(_state);
        _writes[0] = {};
    }
}

void JacdacPixels::forgetWrites() {
    Jacdac.dropState(_state);
    _writes[0] = {};
    _shown = 0;
}

bool JacdacPixels::configure() {
    leaveOldModule();
    if (!configureFirst()) {
        if (kept()) {
            keepState(false);  // the bus writes it in the background, then the rest
        }
        return false;
    }
    const int count = _leds.numPixels();
    if (count == 0) {
        // No answer: asked again at the next call. What the bus has to write to this module
        // after its restart stays due: this call wrote nothing.
        return false;
    }
    _count = static_cast<uint8_t>(count < _maxPixels ? count : _maxPixels);
    // Another object wrote to this module since and the bus keeps its writes: they stay, with
    // the image the module shows. This one writes the settings, the brightness asked last.
    const Light* known = lightOf(boundId());
    if (known != nullptr && kept()) {
        _brightness = known->brightness;  // asked last for this module, maybe by another object
    }
    // The same for an object that never wrote to it: its first call does not take the module
    // over, only an image does (send()).
    const bool lent =
        !kept() && known != nullptr && Jacdac.touchState(boundId(), _leds.index(), true);
    if (_state.displaced()) {
        _shown = 0;  // not the image the module shows: never written back
    }
    bool ok = _leds.setBrightness(lent ? known->brightness : _brightness);
    enlist(boundId(), _leds.serviceClass(), _leds.index());
    share();
    Light* light = lightOf(boundId());
    ok = ok && light != nullptr && light->cap >= 0;
    if (lent) {
        if (!ok) {
            Jacdac.touchState(boundId(), _leds.index(), false);  // written in the background
        }
        return ok;
    }
    if (light != nullptr) {
        light->brightness = _brightness;
    }
    if (ok && _shown != 0 && _shown == _count) {
        // A module that restarted is dark: the image shown, once its current is capped.
        ok = _leds.showPacked(shown(), _shownLen);
    }
    // Not all acknowledged: the bus writes them in the background. All of them, but the image
    // of this call is still to come: its acknowledgement is the one that counts.
    keepState(ok, !_drawing);
    return ok;
}

// Shows the buffer and keeps a copy of it, the image a restarted module gets again.
void JacdacPixels::send() {
    _shownLen = _leds.packPixels(_buffer, static_cast<uint8_t>(3 * _count), shown());
    _shown = _count;
    const bool ok = _leds.showPacked(shown(), _shownLen);
    // The bus writes this image from now on. At once, after the settings, if the module did not
    // acknowledge it or one of them.
    keepState(ok && isConfigured());
    if (!ok) {
        reconfigure();  // not acknowledged: the settings and this image again at the next call
    }
}

bool JacdacPixels::ready() {
    if (!bind()) {
        return false;
    }
    share();
    return true;
}

int JacdacPixels::numPixels() {
    JacdacBus::Guard guard(Jacdac);
    return ready() ? _count : 0;
}

void JacdacPixels::fill(float red, float green, float blue) {
    if (!jacdacAllFinite({red, green, blue})) {
        return;
    }
    JacdacBus::Guard guard(Jacdac);  // the background never sends an image half written
    _shown = 0;  // a new image: the old one is not sent first, nor later if this one is lost
    _writes[3].len = 0;
    _drawing = true;
    const bool there = ready();
    _drawing = false;
    if (!there) {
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
    JacdacBus::Guard guard(Jacdac);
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
    JacdacBus::Guard guard(Jacdac);
    _shown = 0;
    _writes[3].len = 0;
    _drawing = true;
    const bool there = ready();
    _drawing = false;
    if (there) {
        send();
    }
}

void JacdacPixels::setBrightness(float percent) {
    if (!jacdacAllFinite({percent})) {
        return;
    }
    JacdacBus::Guard guard(Jacdac);
    const float clamped = percent < 0 ? 0 : (percent > 100 ? 100 : percent);
    _brightness = toByte(clamped * 255 / 100);
    Light* light = lightOf(boundId());
    if (light != nullptr && kept()) {
        light->brightness = _brightness;  // the bus reads it there, even asked without the module
    }
    if (!ready()) {
        return;
    }
    const bool ok = _leds.setBrightness(_brightness);
    light = lightOf(boundId());
    if (light != nullptr) {
        light->brightness = _brightness;  // the last one asked for this module
    }
    if (!kept()) {
        if (_state.displaced()) {
            _shown = 0;  // another object wrote to this module since: not the image it shows
        }
        if (Jacdac.touchState(boundId(), _leds.index(), ok && isConfigured())) {
            return;  // the bus keeps the writes of another object: its image, this brightness
        }
    }
    if (kept() || _state.displaced()) {
        keepState(ok && isConfigured());
    }
}
