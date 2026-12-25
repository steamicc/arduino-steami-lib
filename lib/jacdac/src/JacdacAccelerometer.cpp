// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacAccelerometer.h"

#include <math.h>
#include <string.h>

namespace {
constexpr uint8_t EVENT_FIRST = 0x81;  // the first gesture, the others follow in order
constexpr uint8_t GESTURE_COUNT = static_cast<uint8_t>(JacdacGesture::FORCE_2G) + 1;
constexpr float UNITS_PER_G = 1048576.0f;   // i12.20
constexpr uint32_t ANNOUNCE_DUE_MS = 1000;  // an announce comes every 500 ms
}  // namespace

JacdacForces JacdacAccelerometerService::forces() {
    int32_t told[3];
    uint8_t reply[sizeof(told)];
    uint8_t len = sizeof(reply);
    if (!reading(reply, len) || len < sizeof(reply)) {
        return {NAN, NAN, NAN};
    }
    memcpy(told, reply, sizeof(told));
    return {-static_cast<float>(told[1]) / UNITS_PER_G, static_cast<float>(told[0]) / UNITS_PER_G,
            -static_cast<float>(told[2]) / UNITS_PER_G};
}

JacdacAccelerometer::~JacdacAccelerometer() {
    stopListening();
}

bool JacdacAccelerometer::configure() {
    // Kept for the same service: the bus knows the last event heard on it.
    if (_listening && (memcmp(_heardId, _accelerometer.deviceId(), JACDAC_ID_SIZE) != 0 ||
                       _heardIndex != _accelerometer.index())) {
        stopListening();
    }
    memcpy(_heardId, _accelerometer.deviceId(), JACDAC_ID_SIZE);
    _heardIndex = _accelerometer.index();
    _listening = Jacdac.subscribe(_heardId, _heardIndex, &JacdacAccelerometer::onEvent, this);
    const bool ahead = _wokenAhead && millis() - _wokenAt < ANNOUNCE_DUE_MS;
    _wokenAhead = false;
    if (ahead && _accelerometer.status() == 0) {
        return true;  // the announce of the restart, and it already measures
    }
    return JacdacSensorModule::configure();
}

void JacdacAccelerometer::unbound() {
    stopListening();
}

void JacdacAccelerometer::stopListening() {
    if (_listening) {
        Jacdac.unsubscribe(_heardId, _heardIndex);
        _listening = false;
    }
}

void JacdacAccelerometer::onEvent(void* ctx, uint8_t code, const uint8_t*, uint8_t) {
    JacdacAccelerometer* self = static_cast<JacdacAccelerometer*>(ctx);
    if (code >= EVENT_FIRST && code - EVENT_FIRST < GESTURE_COUNT) {
        self->_seen = self->_seen | static_cast<uint16_t>(1U << (code - EVENT_FIRST));
    }
}

JacdacForces JacdacAccelerometer::read() {
    JacdacBus::Guard guard(Jacdac);
    const JacdacForces none{NAN, NAN, NAN};
    if (!bind()) {
        return none;
    }
    auto zeros = [](const JacdacForces& g) { return g.x == 0 && g.y == 0 && g.z == 0; };
    JacdacForces g = _accelerometer.forces();
    if (!zeros(g)) {
        return g;
    }
    const int status = _accelerometer.status();
    if (status == 0) {
        return g;  // three zeros from an awake module: a free fall
    }
    if (status > 0 && isConfigured()) {  // it restarted, its announce is to come
        reconfigure();
        if (bind()) {
            g = _accelerometer.forces();
            _wokenAhead = isConfigured();
            _wokenAt = millis();
        }
    }
    return zeros(g) ? none : g;
}

float JacdacAccelerometer::strength() {
    const JacdacForces g = read();
    return sqrtf(g.x * g.x + g.y * g.y + g.z * g.z);
}

bool JacdacAccelerometer::wasGesture(JacdacGesture gesture) {
    JacdacBus::Guard guard(Jacdac);
    bind();
    const uint16_t bit = static_cast<uint16_t>(1U << static_cast<uint8_t>(gesture));
    const bool seen = (_seen & bit) != 0;
    _seen = _seen & static_cast<uint16_t>(~bit);
    return seen;
}
