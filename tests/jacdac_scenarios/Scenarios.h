// SPDX-License-Identifier: GPL-3.0-or-later
// The scenarios of the emulated Jacdac suite (tests/jacdac_emulated) and their helpers. Each
// scenario is the C++ body of a board script of tests/test_jacdac_emulated_hardware.py of
// micropython-steami-lib; it writes the script's `result` into `out`.
#pragma once

#include <Arduino.h>
#include <SteamiJacdac.h>
#include <stddef.h>
#include <stdint.h>

#include "../jacdac_emulator/Json.h"

struct Scenario {
    const char* name;  // the MicroPython test name, without test_ and _hardware
    void (*run)(const char* arg, Json& out);  // `arg`: what follows the name in `run`, or ""
};

extern const Scenario SCENARIOS[];
extern const size_t SCENARIO_COUNT;

/// Prints "SYNC <name>": the PC sends the emulator its actions when it reads that line.
void sync(const char* name);

/// Prints "WAIT <name>" and stands still until the PC answers "go": the PC sends that line once
/// its emulator actions are done, so none of them can come after what the scenario does next.
/// False, with "ERR no go after WAIT <name>" printed, when no answer came within 5 s: the
/// scenario ends there.
bool syncAndWait(const char* name);

/// The device id as a string of 16 lowercase hex digits (MicroPython `id.hex()`).
void jsonId(Json& out, const uint8_t id[JACDAC_ID_SIZE]);

/// A reading with two decimals, or null when it is NaN.
void jsonPercent(Json& out, float value);

/// Reads 16 hex digits into `id`; false if `hex` is anything else.
bool parseId(const char* hex, uint8_t id[JACDAC_ID_SIZE]);

/// The device of the bus with this id, or nullptr. Find it again after every wait: the table
/// of the bus moves when it sorts or forgets a device.
const JacdacDevice* deviceById(const uint8_t id[JACDAC_ID_SIZE]);

/// Starts the bus unless it is started (MicroPython `jacdac.get_bus()`).
void startBus();

/// A rotary position in clicks, or null when it is NaN.
void jsonClicks(Json& out, float value);

// -- scenarios ------------------------------------------------------------------------------

void scenarioLineScan(const char* arg, Json& out);
void scenarioDiscovery(const char* arg, Json& out);
void scenarioKeycap(const char* arg, Json& out);
void scenarioRotary(const char* arg, Json& out);
void scenarioSliderAndLight(const char* arg, Json& out);
void scenarioMagnet(const char* arg, Json& out);
void scenarioRing(const char* arg, Json& out);
void scenarioRestartClicks(const char* arg, Json& out);
void scenarioRestartedRing(const char* arg, Json& out);
void scenarioRestartedRingWithoutACall(const char* arg, Json& out);
void scenarioUnplug(const char* arg, Json& out);
void scenarioTwoOfAKind(const char* arg, Json& out);
void scenarioChoose(const char* arg, Json& out);
void scenarioMuteGet(const char* arg, Json& out);
void scenarioMuteAck(const char* arg, Json& out);
void scenarioIdentify(const char* arg, Json& out);
void scenarioClimateActionKit(const char* arg, Json& out);
void scenarioPhSensor(const char* arg, Json& out);
void scenarioKitB(const char* arg, Json& out);
void scenarioUltrasonic(const char* arg, Json& out);
void scenarioServo(const char* arg, Json& out);
void scenarioClimateActionKitOthers(const char* arg, Json& out);
void scenarioTraffic(const char* arg, Json& out);
void scenarioFrameShape(const char* arg, Json& out);
void scenarioFrameShapeUnderInterrupts(const char* arg, Json& out);
void scenarioFramesInARow(const char* arg, Json& out);
void scenarioPressBeforeAnnounce(const char* arg, Json& out);
void scenarioRingSameCounter(const char* arg, Json& out);
void scenarioServoSameCounter(const char* arg, Json& out);
void scenarioUltrasonicBeforeAnnounce(const char* arg, Json& out);
