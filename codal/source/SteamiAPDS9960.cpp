// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiAPDS9960.h"

#include <CodalComponent.h>

#include "SteamiEvents.h"

using codal::Event;

void SteamiAPDS9960::measure() {
    const uint8_t enabled = mode();
    const bool gesture = (enabled & APDS9960_ENABLE_GEN) != 0;
    const bool proximity = !gesture && (enabled & APDS9960_ENABLE_PEN) != 0;

    if ((enabled & APDS9960_ENABLE_AEN) != 0 || (!gesture && !proximity)) {
        measureLight();
    }
    if (proximity && started()) {
        measureProximity();
    }
    if (gesture && started()) {
        measureGesture();
    }
}

void SteamiAPDS9960::measureLight() {
    Measure result = _last;
    if (!ambientLight(result.ambient) || !redLight(result.red) || !greenLight(result.green) ||
        !blueLight(result.blue) || !started()) {
        return;
    }
    _last = result;
    Event(DEVICE_ID_LIGHT_SENSOR, STEAMI_EVT_DATA_UPDATE);
}

void SteamiAPDS9960::measureProximity() {
    uint8_t value;
    if (!proximity(value) || !started()) {
        return;
    }
    _last.proximity = value;
    Event(STEAMI_ID_PROXIMITY, STEAMI_EVT_DATA_UPDATE);
}

void SteamiAPDS9960::measureGesture() {
    const Gesture gesture = readGesture();
    if (gesture == Gesture::NONE || !started()) {
        return;
    }
    _last.gesture = gesture;
    Event(STEAMI_ID_HAND_GESTURE, static_cast<uint16_t>(gesture));
}
