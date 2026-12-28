// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacServo.h"

#include <stdio.h>
#include <string.h>

namespace {
constexpr uint16_t REG_ENABLED = 0x01;
constexpr uint16_t REG_ANGLE = 0x02;  // i16.16 degrees
constexpr float MAX_DEGREES = 360;
const uint8_t ON = 1;
}  // namespace

void JacdacServoService::packAngle(float degrees, uint8_t payload[4]) {
    const float limited =
        degrees < -MAX_DEGREES ? -MAX_DEGREES : (degrees > MAX_DEGREES ? MAX_DEGREES : degrees);
    const uint32_t raw = static_cast<uint32_t>(static_cast<int32_t>(limited * 65536));
    payload[0] = static_cast<uint8_t>(raw);
    payload[1] = static_cast<uint8_t>(raw >> 8);
    payload[2] = static_cast<uint8_t>(raw >> 16);
    payload[3] = static_cast<uint8_t>(raw >> 24);
}

bool JacdacServoService::setAngle(const uint8_t payload[4]) {
    return set(REG_ANGLE, payload, 4);
}

bool JacdacServoService::setEnabled(bool enabled) {
    const uint8_t value = enabled ? 1 : 0;
    return set(REG_ENABLED, &value, 1);
}

// The angle is not written again any more, at the next call nor in the background.
void JacdacServo::forgetAngle() {
    _hasAngle = false;
    Jacdac.dropState(_state);
}

void JacdacServo::forgetWrites() {
    forgetAngle();
}

// Gives the two writes to the bus: the angle, then the output switched on, always both and in
// that order. Only once this module acknowledged both: the background never switches on an
// output whose angle this module was never heard to take.
void JacdacServo::keepState() {
    _writes[0] = {_angle, JACDAC_SET | REG_ANGLE, sizeof(_angle)};
    _writes[1] = {&ON, JACDAC_SET | REG_ENABLED, 1};
    Jacdac.keepState(_state, _angleId, _servo.index(), _servo.serviceClass(), _writes, 2, true);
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
    if (_hasAngle && (_state.displaced() || memcmp(_angleId, boundId(), JACDAC_ID_SIZE) != 0)) {
        // Another module: its arm was never told an angle. Or another object set this output
        // since: its angle is the one to come back to, not this one.
        forgetAngle();
    }
    if (!_found) {
        char detail[40];
        snprintf(detail, sizeof(detail), "no output %d on this module", _output);
        Jacdac.say(name(), detail, "J06");
        return true;
    }
    if (!_hasAngle) {
        return true;
    }
    // The same module restarted: back to its angle, then switched on. True: what the bus had
    // queued is given up. False: tried again at the next call. The bus goes on with what it had
    // queued, if this module had acknowledged both before it restarted: nothing otherwise.
    _enabled = _servo.setAngle(_angle) && _servo.setEnabled(true);
    if (_enabled) {
        keepState();
    }
    return _enabled;
}

void JacdacServo::setAngle(float degrees) {
    if (!jacdacAllFinite({degrees})) {
        return;
    }
    JacdacBus::Guard guard(Jacdac);  // the background never sends an angle half written
    forgetAngle();  // a new angle: the old one is not set first, nor later if this one is lost
    if (!bind()) {
        // No module: the angle is lost, but it is the one asked last for its output. The older
        // angle of another object is not the one to come back to: nothing is replayed for that
        // output, and that object forgets it. The output this object was bound to, or the only
        // servo output with an angle kept if it never was; with several it cannot tell.
        Jacdac.displaceState(_found ? boundId() : nullptr, _servo.index(), _servo.serviceClass());
        return;
    }
    if (!_found) {
        return;
    }
    JacdacServoService::packAngle(degrees, _angle);
    _hasAngle = true;
    memcpy(_angleId, boundId(), JACDAC_ID_SIZE);
    const bool set = _servo.setAngle(_angle);
    if (set && !_enabled) {  // after the angle: the arm goes straight to it
        _enabled = _servo.setEnabled(true);
    }
    // This output is this object's from now on: the older angle of another object is not
    // replayed, and that object forgets it. The bus sets this one again by itself if the module
    // restarts, but only once the module acknowledged the angle and the switching on.
    keepState();
    if (!set || !_enabled) {
        Jacdac.dropState(_state);
    }
    if (!set) {
        reconfigure();  // not acknowledged: set again at the next call, and no power before
    }
}
