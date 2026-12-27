// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacServo.h"

#include <stdio.h>
#include <string.h>

namespace {
constexpr uint16_t REG_ENABLED = 0x01;
constexpr uint16_t REG_ANGLE = 0x02;  // i16.16 degrees
constexpr float MAX_DEGREES = 360;
}  // namespace

bool JacdacServoService::setAngle(float degrees) {
    const float limited =
        degrees < -MAX_DEGREES ? -MAX_DEGREES : (degrees > MAX_DEGREES ? MAX_DEGREES : degrees);
    const uint32_t raw = static_cast<uint32_t>(static_cast<int32_t>(limited * 65536));
    const uint8_t payload[4] = {static_cast<uint8_t>(raw), static_cast<uint8_t>(raw >> 8),
                                static_cast<uint8_t>(raw >> 16), static_cast<uint8_t>(raw >> 24)};
    return set(REG_ANGLE, payload, sizeof(payload));
}

bool JacdacServoService::setEnabled(bool enabled) {
    const uint8_t value = enabled ? 1 : 0;
    return set(REG_ENABLED, &value, 1);
}

bool JacdacServo::configure() {
    _enabled = false;  // a servo module starts with its outputs off
    _found = false;
    const JacdacDevice* d = Jacdac.find(boundId());
    int seen = 0;
    for (uint8_t i = 0; d != nullptr && i < d->serviceCount; i++) {
        if (d->services[i] == _servo.serviceClass() && ++seen == _output) {
            moveService(_servo, static_cast<uint8_t>(i + 1));
            _found = true;
        }
    }
    if (!_found) {
        char detail[40];
        snprintf(detail, sizeof(detail), "no output %d on this module", _output);
        Jacdac.say(name(), detail, "J06");
        return true;
    }
    if (_hasAngle && memcmp(_angleId, boundId(), JACDAC_ID_SIZE) != 0) {
        _hasAngle = false;  // another module: its arm was never told an angle
    }
    if (!_hasAngle) {
        return true;
    }
    // The same module restarted: back to its angle, then switched on. False: tried again.
    if (!_servo.setAngle(_angle)) {
        return false;
    }
    _enabled = _servo.setEnabled(true);
    return _enabled;
}

void JacdacServo::setAngle(float degrees) {
    if (!jacdacAllFinite({degrees})) {
        return;
    }
    _hasAngle = false;  // a new angle: the old one is not set first, nor later if this one is lost
    if (!bind() || !_found) {
        return;
    }
    _angle = degrees;
    _hasAngle = true;
    memcpy(_angleId, boundId(), JACDAC_ID_SIZE);
    if (!_servo.setAngle(degrees)) {
        reconfigure();  // not acknowledged: set again at the next call, and no power before
        return;
    }
    if (!_enabled) {  // after the angle: the arm goes straight to it
        _enabled = _servo.setEnabled(true);
    }
}
