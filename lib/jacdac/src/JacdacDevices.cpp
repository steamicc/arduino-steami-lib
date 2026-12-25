// SPDX-License-Identifier: GPL-3.0-or-later
// Jacdac.printDevices(): the modules on the bus, by name.

#include <stdio.h>
#include <string.h>

#include "JacdacBus.h"

namespace {

struct ProductName {
    uint32_t product;
    const char* name;
};

// From devices/kittenbot/*.json and devices/forward-education/*.json of microsoft/jacdac.
constexpr ProductName NAMES[] = {
    {926152985, "Keycap Button"},
    {984959466, "Rotary Button"},
    {1054684252, "Slider"},
    {973683863, "Light Sensor"},
    {1017391393, "Light Sensor"},
    {881631743, "Magnet Sensor"},
    {1018441315, "Magnet Sensor"},
    {924243657, "RGB Ring"},
    {946180442, "RGB Ring"},
    {1031216668, "Accelerometer"},
    {998683858, "Env Sensor"},
    {837852806, "Haptic"},
    {1015787249, "Power"},
    {830413461, "Relay"},
    {1033734884, "RGB Strip"},
    {918447378, "Servo"},
    {983895657, "Ultrasonic Sensor"},
    {870361737, "Moisture Sensor"},
    {1005257879, "Solar Sensor"},
    {926591985, "Sonar Sensor"},
    {932148851, "Dial Button"},
    {1064434129, "Touch Sensor"},
    {1054009247, "LED Lights"},
    {1000568338, "Line Sensor"},
};

// Product identifiers already read, by device id.
struct Known {
    uint8_t id[JACDAC_ID_SIZE];
    uint32_t product;
    bool used;
};
Known known[JACDAC_MAX_DEVICES] = {};

const char* nameOf(uint32_t product) {
    for (const ProductName& n : NAMES) {
        if (n.product == product) {
            return n.name;
        }
    }
    return nullptr;
}

bool productOf(JacdacBus& bus, const JacdacDevice& d, uint32_t& product) {
    for (const Known& k : known) {
        if (k.used && memcmp(k.id, d.id, JACDAC_ID_SIZE) == 0) {
            product = k.product;
            return true;
        }
    }
    uint8_t reply[4];
    uint8_t len = sizeof(reply);
    if (!bus.get(d, JACDAC_CONTROL, JACDAC_REG_PRODUCT, reply, len) || len < 4) {
        return false;
    }
    product = reply[0] | reply[1] << 8 | reply[2] << 16 | static_cast<uint32_t>(reply[3]) << 24;
    for (Known& k : known) {
        if (!k.used) {
            memcpy(k.id, d.id, JACDAC_ID_SIZE);
            k.product = product;
            k.used = true;
            break;
        }
    }
    return true;
}

}  // namespace

size_t JacdacBus::printDevices(Print& out) {
    Guard guard(*this);
    if (!_started) {
        start();
    }
    poll();
    // Copied first: reading product identifiers polls, and the table may change meanwhile.
    uint8_t ids[JACDAC_MAX_DEVICES][JACDAC_ID_SIZE];
    const size_t n = _count;
    for (size_t i = 0; i < n; i++) {
        memcpy(ids[i], device(i).id, JACDAC_ID_SIZE);
    }
    size_t printed = 0;
    for (size_t i = 0; i < n; i++) {
        const JacdacDevice* d = find(ids[i]);
        if (d == nullptr) {
            continue;
        }
        char text[24];
        jacdacHexId(d->id, text);
        out.print(text);
        out.print(" ");
        uint32_t product = 0;
        const bool known = productOf(*this, *d, product);
        d = find(ids[i]);
        const char* name = known ? nameOf(product) : nullptr;
        if (name != nullptr) {
            out.print(name);
        } else {
            if (known) {
                snprintf(text, sizeof(text), "%lu", static_cast<unsigned long>(product));
                out.print(text);
            } else {
                out.print("?");
            }
            for (uint8_t s = 0; d != nullptr && s < d->serviceCount; s++) {
                snprintf(text, sizeof(text), " %08lx", static_cast<unsigned long>(d->services[s]));
                out.print(text);
            }
        }
        out.print("\n");
        printed++;
    }
    return printed;
}
