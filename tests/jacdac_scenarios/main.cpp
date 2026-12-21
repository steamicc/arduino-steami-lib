// SPDX-License-Identifier: GPL-3.0-or-later
//
// Scenario firmware of the emulated Jacdac suite: runs one scenario of lib/jacdac per boot, on
// a command of the PC (tests/jacdac_emulated), against the Jacdac module emulator. Serial
// protocol at 115200 baud, one line per message (README.md):
//   boot           READY {"scenarios":[...]}
//   run <name> [a] the scenario's own lines, then RESULT <json> and DONE
//   errors         ERR unknown scenario <name> | ERR reset first | ERR unknown command

#include <Arduino.h>
#include <string.h>

#include "Scenarios.h"

const Scenario SCENARIOS[] = {
    {"line_scan", scenarioLineScan},
};
const size_t SCENARIO_COUNT = sizeof(SCENARIOS) / sizeof(SCENARIOS[0]);

namespace {

constexpr size_t LINE_MAX = 96;
char line[LINE_MAX];
size_t length = 0;
bool overflow = false;
bool ran = false;  // one scenario per boot: each starts from a fresh library

void printReady() {
    Json json;
    json.beginObject().key("scenarios").beginArray();
    for (size_t i = 0; i < SCENARIO_COUNT; i++) {
        json.str(SCENARIOS[i].name);
    }
    json.endArray().endObject();
    Serial.print("READY ");
    Serial.println(json.text().c_str());
}

const Scenario* findScenario(const char* name) {
    for (size_t i = 0; i < SCENARIO_COUNT; i++) {
        if (strcmp(SCENARIOS[i].name, name) == 0) {
            return &SCENARIOS[i];
        }
    }
    return nullptr;
}

void handle(char* text) {
    if (strncmp(text, "run ", 4) != 0) {
        Serial.println("ERR unknown command");
        return;
    }
    char* name = text + 4;
    const char* arg = "";
    char* space = strchr(name, ' ');
    if (space != nullptr) {
        *space = '\0';
        arg = space + 1;
    }
    if (ran) {
        Serial.println("ERR reset first");
        return;
    }
    const Scenario* scenario = findScenario(name);
    if (scenario == nullptr) {
        Serial.print("ERR unknown scenario ");
        Serial.println(name);
        return;
    }
    ran = true;
    Json out;
    scenario->run(arg, out);
    Serial.print("RESULT ");
    Serial.println(out.text().c_str());
    Serial.println("DONE");
    Serial.flush();
}

}  // namespace

void setup() {
    Serial.begin(115200);
    printReady();
}

void loop() {
    while (Serial.available() > 0) {
        const char c = static_cast<char>(Serial.read());
        if (c == '\r') {
            continue;
        }
        if (c != '\n') {
            if (length < LINE_MAX - 1) {
                line[length++] = c;
            } else {
                overflow = true;
            }
            continue;
        }
        line[length] = '\0';
        if (overflow) {
            Serial.println("ERR unknown command");
        } else if (length > 0) {
            handle(line);
        }
        length = 0;
        overflow = false;
    }
}
