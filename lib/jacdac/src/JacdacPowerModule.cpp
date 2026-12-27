// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacPowerModule.h"

#include <string.h>

namespace {
constexpr uint16_t REG_POWER_STATUS = 0x181;
constexpr uint8_t EVENT_STATUS_CHANGED = 0x03;
constexpr uint8_t OVERLOAD = 2;
constexpr const char* STATUS[] = {"DISALLOWED", "POWERING", "OVERLOAD", "OVERPROVISION"};
constexpr uint8_t PRIORITY[] = {OVERLOAD, 1, 3, 0};
}  // namespace

JacdacPowerModule::~JacdacPowerModule() {
    for (const Channel& c : _channels) {
        if (c.used) {
            Jacdac.unsubscribe(c.id, c.index, this);
        }
    }
}

bool JacdacPowerModule::listen() {
    if (!bind()) {
        return false;
    }
    for (size_t i = 0; i < Jacdac.deviceCount(); i++) {
        const JacdacDevice& d = Jacdac.device(i);
        const int index = d.index(JACDAC_POWER_CLASS);
        if (index < 0) {
            continue;
        }
        Channel* place = nullptr;
        Channel* absent = nullptr;  // a module that left the bus
        bool heard = false;
        for (Channel& c : _channels) {
            if (!c.used) {
                place = place == nullptr ? &c : place;
            } else if (memcmp(c.id, d.id, JACDAC_ID_SIZE) == 0) {
                heard = true;
            } else if (Jacdac.find(c.id) == nullptr) {
                absent = &c;
            }
        }
        if (heard) {
            continue;
        }
        if (place == nullptr && absent != nullptr) {
            Jacdac.unsubscribe(absent->id, absent->index, this);
            absent->used = false;
            place = absent;
        }
        if (place != nullptr && Jacdac.subscribe(d.id, static_cast<uint8_t>(index),
                                                 &JacdacPowerModule::onEvent, this)) {
            memcpy(place->id, d.id, JACDAC_ID_SIZE);
            place->index = static_cast<uint8_t>(index);
            place->used = true;
        }
    }
    return true;
}

void JacdacPowerModule::onEvent(void* ctx, uint8_t code, const uint8_t* payload, uint8_t len) {
    if (code == EVENT_STATUS_CHANGED && len > 0 && payload[0] == OVERLOAD) {
        static_cast<JacdacPowerModule*>(ctx)->_overloaded = true;
    }
}

String JacdacPowerModule::status() {
    if (!listen()) {
        return String();
    }
    bool told[sizeof(PRIORITY)] = {};
    for (const Channel& c : _channels) {
        const JacdacDevice* d = c.used ? Jacdac.find(c.id) : nullptr;
        uint8_t reply[1];
        uint8_t len = sizeof(reply);
        if (d != nullptr && Jacdac.get(*d, c.index, REG_POWER_STATUS, reply, len) && len > 0 &&
            reply[0] < sizeof(told)) {
            told[reply[0]] = true;
        }
    }
    for (const uint8_t status : PRIORITY) {
        if (told[status]) {
            return String(STATUS[status]);
        }
    }
    return String();
}

bool JacdacPowerModule::wasOverloaded() {
    JacdacBus::Guard guard(Jacdac);
    listen();
    const bool overloaded = _overloaded;
    _overloaded = false;
    return overloaded;
}
