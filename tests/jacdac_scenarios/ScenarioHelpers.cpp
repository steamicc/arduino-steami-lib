// SPDX-License-Identifier: GPL-3.0-or-later
#include <math.h>

#include "Scenarios.h"

void sync(const char* name) {
    Serial.print("SYNC ");
    Serial.println(name);
    Serial.flush();
}

void jsonId(Json& out, const uint8_t id[JACDAC_ID_SIZE]) {
    char hex[2 * JACDAC_ID_SIZE + 1];
    jacdacHexId(id, hex);
    out.str(hex);
}

void jsonPercent(Json& out, float value) {
    if (isnan(value)) {
        out.null();
    } else {
        out.centi(lroundf(value * 100));
    }
}

void jsonClicks(Json& out, float value) {
    if (isnan(value)) {
        out.null();
    } else {
        out.integer(lroundf(value));
    }
}

namespace {

int hexDigit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

}  // namespace

static bool readId(const char* hex, uint8_t id[JACDAC_ID_SIZE]) {
    if (hex == nullptr || strlen(hex) != 2 * JACDAC_ID_SIZE) {
        return false;
    }
    for (size_t i = 0; i < JACDAC_ID_SIZE; i++) {
        const int high = hexDigit(hex[2 * i]);
        const int low = hexDigit(hex[2 * i + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        id[i] = static_cast<uint8_t>(high << 4 | low);
    }
    return true;
}

bool parseId(const char* hex, uint8_t id[JACDAC_ID_SIZE]) {
    if (readId(hex, id)) {
        return true;
    }
    Serial.print("ERR bad id ");  // the PC stops there, with the reason
    Serial.println(hex == nullptr ? "" : hex);
    return false;
}

const JacdacDevice* deviceById(const uint8_t id[JACDAC_ID_SIZE]) {
    Jacdac.poll();
    return Jacdac.find(id);
}

void startBus() {
    if (!Jacdac.started()) {
        Jacdac.start();
    }
}
