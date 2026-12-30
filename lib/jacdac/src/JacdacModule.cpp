// SPDX-License-Identifier: GPL-3.0-or-later

#include "JacdacModule.h"

#include <stdio.h>
#include <string.h>

bool JacdacService::get(uint16_t reg, uint8_t* out, uint8_t& len) {
    const JacdacDevice* d = Jacdac.find(_id);
    return d != nullptr && Jacdac.get(*d, _index, reg, out, len);
}

bool JacdacService::set(uint16_t reg, const uint8_t* payload, uint8_t len) {
    const JacdacDevice* d = Jacdac.find(_id);
    return d != nullptr && Jacdac.set(*d, _index, reg, payload, len);
}

bool JacdacService::ackedCommand(uint16_t command, const uint8_t* payload, uint8_t len) {
    const JacdacDevice* d = Jacdac.find(_id);
    return d != nullptr && Jacdac.set(*d, _index, command, payload, len, 0);
}

void JacdacService::command(uint16_t command, const uint8_t* payload, uint8_t len) {
    const JacdacDevice* d = Jacdac.find(_id);
    if (d != nullptr) {
        Jacdac.command(*d, _index, command, payload, len);
    }
}

JacdacModule::JacdacModule(const char* name, const char* className, JacdacService* const* services,
                           uint8_t count, const uint32_t* excludes, uint8_t excludeCount,
                           int number)
    : _name(name),
      _className(className),
      _services(services),
      _count(count),
      _excludes(excludes),
      _excludeCount(excludeCount),
      _number(number) {}

JacdacModule::~JacdacModule() {
    JacdacBus::Guard guard(Jacdac);
    Jacdac.release(*this);
}

bool JacdacModule::isKey(const char* kind, int number) const {
    return number == _number && strcmp(kind, _className) == 0;
}

bool JacdacModule::matches(const JacdacDevice& d) const {
    if (_unmatchable) {
        return false;
    }
    for (uint8_t i = 0; i < _count; i++) {
        if (d.index(_services[i]->serviceClass()) < 0) {
            return false;
        }
    }
    for (uint8_t i = 0; i < _excludeCount; i++) {
        if (d.index(_excludes[i]) >= 0) {
            return false;
        }
    }
    return true;
}

bool JacdacModule::bind() {
    JacdacBus::Guard guard(Jacdac);
    if (!Jacdac.started()) {
        Jacdac.start();
    }
    Jacdac.poll();
    const JacdacDevice* d = Jacdac.claim(*this);
    if (d == nullptr) {
        if (_bound) {  // its holder is kept: plugged back, the module is its again
            _bound = false;
            unbound();
        }
        if (!_missingSaid) {
            _missingSaid = true;
            tellMissing();
        }
        return false;
    }
    if (!_bound || d->generation != _generation) {  // a new device, or the same one restarted
        const bool moved = _bound && memcmp(d->id, _id, JACDAC_ID_SIZE) != 0;
        memcpy(_id, d->id, JACDAC_ID_SIZE);
        _generation = d->generation;
        _bound = true;
        for (uint8_t i = 0; i < _count; i++) {
            memcpy(_services[i]->_id, d->id, JACDAC_ID_SIZE);
            _services[i]->_index = static_cast<uint8_t>(d->index(_services[i]->serviceClass()));
        }
        _missingSaid = false;
        if (!_boundOnce || moved) {
            tellIgnored();
            tellMissingPower();
        }
        _boundOnce = true;
        _configured = false;
    }
    if (!_configured) {  // until a whole configuration got its answers
        _configured = configure();
    }
    keepListening();
    return true;
}

void JacdacModule::tellMissing() {
    // A Power module without its charger switches off the whole chain.
    bool silent = needsPower();
    const uint32_t now = millis();
    for (size_t i = 0; i < Jacdac.deviceCount(); i++) {
        if (now - Jacdac.device(i).seen < JACDAC_SILENT_MS) {
            silent = false;
        }
    }
    Jacdac.say(_name,
               silent ? "not on the Jacdac bus, nor any module: "
                        "check the charger of the Power module"
                      : "not on the Jacdac bus",
               "J01");
}

void JacdacModule::tellIgnored() {
    const size_t ignored = Jacdac.ignored(*this);
    if (ignored == 0) {
        return;
    }
    char detail[96];
    snprintf(detail, sizeof(detail), "%u on the bus, using %02x%02x%02x%02x...; %s(%d) for another",
             static_cast<unsigned>(ignored + 1), _id[0], _id[1], _id[2], _id[3], _className,
             _number == 0 ? 1 : 0);
    Jacdac.say(_name, detail, "J02");
}

void JacdacModule::tellMissingPower() {
    if (!needsPower()) {
        return;
    }
    // Four services: the Breakout Board (three servos, a relay), which has its own supply.
    const JacdacDevice* d = Jacdac.find(_id);
    if (d != nullptr && d->serviceCount >= 4) {
        return;
    }
    for (size_t i = 0; i < Jacdac.deviceCount(); i++) {
        if (Jacdac.device(i).index(JACDAC_POWER_CLASS) >= 0) {
            return;
        }
    }
    Jacdac.say(_name, "plug in the Jacdac Power module", "J05");
}

bool JacdacModule::isConnected() {
    return bind();
}

String JacdacModule::deviceId() {
    if (!bind()) {
        return String();
    }
    char hex[2 * JACDAC_ID_SIZE + 1];
    jacdacHexId(_id, hex);
    return String(hex);
}

void JacdacModule::identify() {
    JacdacBus::Guard guard(Jacdac);  // the device found must not move before the command
    if (!bind()) {
        return;
    }
    const JacdacDevice* d = Jacdac.find(_id);
    if (d != nullptr) {
        Jacdac.command(*d, JACDAC_CONTROL, JACDAC_IDENTIFY);
    }
}
