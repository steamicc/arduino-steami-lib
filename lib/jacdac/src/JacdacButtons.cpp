// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacButtons.h"

#include <math.h>
#include <string.h>

namespace {
constexpr uint8_t EVENT_DOWN = 0x01;
constexpr uint8_t EVENT_UP = 0x02;
}  // namespace

float JacdacButtonService::pressure() {
    uint8_t reply[2];
    uint8_t len = sizeof(reply);
    if (!get(JACDAC_REG_READING, reply, len) || len < 2) {  // pressure, u0.16
        return NAN;
    }
    return (reply[0] | reply[1] << 8) / 65535.0f;
}

float JacdacRotaryEncoderService::position() {
    uint8_t reply[4];
    uint8_t len = sizeof(reply);
    if (!get(JACDAC_REG_READING, reply, len) || len < 4) {  // position, i32 clicks
        return NAN;
    }
    const uint32_t raw =
        reply[0] | reply[1] << 8 | reply[2] << 16 | static_cast<uint32_t>(reply[3]) << 24;
    return static_cast<float>(static_cast<int32_t>(raw));
}

JacdacPresses::~JacdacPresses() {
    stopListening();
}

bool JacdacPresses::configure() {
    // Kept for the same service: the bus knows the last event heard on it.
    if (_listening && (memcmp(_heardId, _button.deviceId(), JACDAC_ID_SIZE) != 0 ||
                       _heardIndex != _button.index())) {
        stopListening();
    }
    memcpy(_heardId, _button.deviceId(), JACDAC_ID_SIZE);
    _heardIndex = _button.index();
    _listening = Jacdac.subscribe(_heardId, _heardIndex, &JacdacPresses::onEvent, this);
    return true;
}

void JacdacPresses::unbound() {
    stopListening();
}

void JacdacPresses::stopListening() {
    if (_listening) {
        Jacdac.unsubscribe(_heardId, _heardIndex);
        _listening = false;
    }
}

void JacdacPresses::onEvent(void* ctx, uint8_t code, const uint8_t*, uint8_t) {
    JacdacPresses* self = static_cast<JacdacPresses*>(ctx);
    if (code == EVENT_DOWN) {
        self->_pressed = true;
        if (self->_presses < JACDAC_MAX_PRESSES) {
            self->_presses = self->_presses + 1;
        }
    } else if (code == EVENT_UP) {
        self->_released = true;
    }
}

bool JacdacPresses::isPressed() {
    return bind() && _button.pressure() >= JACDAC_PRESSED;
}

bool JacdacPresses::wasPressed() {
    JacdacBus::Guard guard(Jacdac);  // no event between the read and the clear
    bind();
    const bool pressed = _pressed;
    _pressed = false;
    return pressed;
}

bool JacdacPresses::wasReleased() {
    JacdacBus::Guard guard(Jacdac);
    bind();
    const bool released = _released;
    _released = false;
    return released;
}

int JacdacPresses::getPresses() {
    JacdacBus::Guard guard(Jacdac);
    bind();
    const int presses = _presses;
    _presses = 0;
    return presses;
}

float JacdacRotaryButton::position() {
    return bind() ? _encoder.position() : NAN;
}
