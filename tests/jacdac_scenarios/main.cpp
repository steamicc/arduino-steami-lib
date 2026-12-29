// SPDX-License-Identifier: GPL-3.0-or-later
//
// Scenario firmware of the emulated Jacdac suite: runs one scenario of lib/jacdac per boot, on
// a command of the PC (tests/jacdac_emulated), against the Jacdac module emulator. Serial
// protocol at 115200 baud, one line per message (README.md):
//   boot           READY {"scenarios":[...]}
//   run <name> [a] the scenario's own lines, then RESULT <json> and DONE
//   go             answers a "WAIT <x>" line of the scenario, which stands still until then
//   errors         ERR unknown scenario <name> | ERR reset first | ERR unknown command

#include <Arduino.h>
#include <string.h>

#include "Scenarios.h"

const Scenario SCENARIOS[] = {
    {"discovery_names_the_six_modules", scenarioDiscovery},
    {"keycap_press_count_and_hold", scenarioKeycap},
    {"rotary_position_and_push_button", scenarioRotary},
    {"slider_and_light_readings", scenarioSliderAndLight},
    {"magnet_events_and_strength", scenarioMagnet},
    {"ring_pixels_brightness_and_power_share", scenarioRing},
    {"restart_between_two_clicks_counts_both", scenarioRestartClicks},
    {"restarted_ring_gets_brightness_and_cap_again", scenarioRestartedRing},
    {"restarted_ring_is_written_again_without_a_call", scenarioRestartedRingWithoutACall},
    {"unplug_then_replug", scenarioUnplug},
    {"two_of_a_kind_get_different_ids", scenarioTwoOfAKind},
    {"choose_binds_the_clicked_one", scenarioChoose},
    {"faults_mute_get_gives_nan_until_next_announce", scenarioMuteGet},
    {"faults_mute_ack_makes_set_fail", scenarioMuteAck},
    {"identify_reaches_the_module", scenarioIdentify},
    {"climate_action_kit_sensors", scenarioClimateActionKit},
    {"ph_sensor", scenarioPhSensor},
    {"kit_b_modules", scenarioKitB},
    {"ultrasonic_sensor", scenarioUltrasonic},
    {"servo_angles", scenarioServo},
    {"climate_action_kit_other_modules", scenarioClimateActionKitOthers},
    {"traffic_of_a_reading_loop_is_printed", scenarioTraffic},
    {"frame_shape_of_a_reading_loop", scenarioFrameShape},
    {"frame_shape_under_interrupts", scenarioFrameShapeUnderInterrupts},
    {"frames_in_a_row_stay_apart", scenarioFramesInARow},
    {"press_before_the_announce_of_a_restart", scenarioPressBeforeAnnounce},
    {"ring_written_again_after_a_second_restart_with_the_same_counter", scenarioRingSameCounter},
    {"servo_written_again_after_a_second_restart_with_the_same_counter", scenarioServoSameCounter},
    {"ultrasonic_gives_no_zero_before_the_announce_of_a_restart", scenarioUltrasonicBeforeAnnounce},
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
        if (c != '\n' && static_cast<unsigned char>(c) < 0x20) {
            continue;  // '\r', and the control bytes a reset of the port may leave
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
