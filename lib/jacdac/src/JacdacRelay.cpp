// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacRelay.h"

namespace {
constexpr uint16_t REG_ACTIVE = 0x01;
}  // namespace

bool JacdacRelayService::setActive(bool active) {
    const uint8_t value = active ? 1 : 0;
    return set(REG_ACTIVE, &value, 1);
}

bool JacdacRelayService::isActive() {
    uint8_t reply[1];
    uint8_t len = sizeof(reply);
    return get(REG_ACTIVE, reply, len) && len > 0 && reply[0] != 0;
}

void JacdacRelay::on() {
    if (bind()) {
        _relay.setActive(true);
    }
}

void JacdacRelay::off() {
    if (bind()) {
        _relay.setActive(false);
    }
}

bool JacdacRelay::isOn() {
    return bind() && _relay.isActive();
}
