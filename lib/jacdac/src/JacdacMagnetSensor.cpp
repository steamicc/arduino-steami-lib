// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacMagnetSensor.h"

#include <math.h>
#include <string.h>

namespace {
constexpr uint8_t EVENT_ACTIVE = 0x01;
constexpr uint8_t EVENT_INACTIVE = 0x02;
}  // namespace

float JacdacMagneticFieldLevelService::strength() {
    uint8_t reply[2];
    uint8_t len = sizeof(reply);
    if (!get(JACDAC_REG_READING, reply, len) || len < 2) {  // strength, i1.15: the sign is the pole
        return NAN;
    }
    const int16_t value = static_cast<int16_t>(reply[0] | reply[1] << 8);
    return fabsf(static_cast<float>(value)) * 100.0f / 32767.0f;
}

JacdacMagnetSensor::~JacdacMagnetSensor() {
    stopListening();
}

bool JacdacMagnetSensor::configure() {
    // Kept for the same service: the bus knows the last event heard on it.
    if (_listening && (memcmp(_heardId, _field.deviceId(), JACDAC_ID_SIZE) != 0 ||
                       _heardIndex != _field.index())) {
        stopListening();
    }
    memcpy(_heardId, _field.deviceId(), JACDAC_ID_SIZE);
    _heardIndex = _field.index();
    _state = -1;
    _listening = Jacdac.subscribe(_heardId, _heardIndex, &JacdacMagnetSensor::onEvent, this);
    return true;
}

void JacdacMagnetSensor::unbound() {
    stopListening();
}

void JacdacMagnetSensor::stopListening() {
    if (_listening) {
        Jacdac.unsubscribe(_heardId, _heardIndex);
        _listening = false;
    }
}

void JacdacMagnetSensor::onEvent(void* ctx, uint8_t code, const uint8_t*, uint8_t) {
    JacdacMagnetSensor* self = static_cast<JacdacMagnetSensor*>(ctx);
    if (code == EVENT_ACTIVE) {
        self->_state = 1;
        self->_came = true;
    } else if (code == EVENT_INACTIVE) {
        self->_state = 0;
    }
}

float JacdacMagnetSensor::strength() {
    return bind() ? _field.strength() : NAN;
}

bool JacdacMagnetSensor::isDetected() {
    if (!bind()) {
        return false;
    }
    if (_state < 0) {
        return _field.strength() >= JACDAC_DETECTED;
    }
    return _state == 1;
}

bool JacdacMagnetSensor::wasDetected() {
    JacdacBus::Guard guard(Jacdac);
    bind();
    const bool came = _came;
    _came = false;
    return came;
}
