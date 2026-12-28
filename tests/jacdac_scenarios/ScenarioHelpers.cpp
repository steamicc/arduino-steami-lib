// SPDX-License-Identifier: GPL-3.0-or-later
#include <math.h>
#include <string.h>

#include "Scenarios.h"

void sync(const char* name) {
    Serial.print("SYNC ");
    Serial.println(name);
    Serial.flush();
}

bool syncAndWait(const char* name) {
    constexpr uint32_t ANSWER_MS = 5000;  // a PC that never answers must not hang the scenario
    Serial.print("WAIT ");
    Serial.println(name);
    Serial.flush();
    char text[8];
    size_t length = 0;
    const uint32_t began = millis();
    while (millis() - began < ANSWER_MS) {
        if (Serial.available() <= 0) {
            continue;
        }
        const char c = static_cast<char>(Serial.read());
        if (c == '\n') {
            text[length] = '\0';
            if (strcmp(text, "go") == 0) {
                return true;
            }
            length = 0;
        } else if (static_cast<unsigned char>(c) >= 0x20 && length < sizeof(text) - 1) {
            text[length++] = c;
        }
    }
    Serial.print("ERR no go after WAIT ");  // the PC stops there, with the reason
    Serial.println(name);
    return false;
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
