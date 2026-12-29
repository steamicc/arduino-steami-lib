// SPDX-License-Identifier: GPL-3.0-or-later

/*
 * Comparison of the temperature sensors of a real STeaMi, on every release.
 *
 *   V1a, V1b: WSEN-HIDS (reference), WSEN-PADS, LIS2MDL, ISM330DL
 *   V1c:      BME280 (reference), LIS2MDL, ISM330DL
 *
 * Verifies:
 * - every sensor answers, and the reference reads a plausible temperature,
 * - without correction, all of them read within 8 degC,
 * - after setTemperatureOffset() against the reference, within 1 degC.
 *
 * The LIS2MDL and the ISM330DL are not thermometers: their datasheets do not guarantee the offset
 * of their temperature. Nothing is saved in the config zone (the calibrate_temperature example of
 * steami_config does that).
 *
 * Twin of tests/scenarios/board_temperature_comparison.yaml of micropython-steami-lib.
 */

#include <Arduino.h>
#include <SteamiBME280.h>
#include <SteamiBoard.h>
#include <SteamiISM330DL.h>
#include <SteamiLIS2MDL.h>
#include <SteamiWsenHids.h>
#include <SteamiWsenPads.h>
#include <math.h>
#include <stdio.h>
#include <unity.h>

static constexpr float MAX_SPREAD_RAW = 8.0f;
static constexpr float MAX_SPREAD_ALIGNED = 1.0f;
static constexpr float MIN_REFERENCE = 5.0f;
static constexpr float MAX_REFERENCE = 50.0f;
// Averaged, so that the noise of one reading does not end up in the offset.
static constexpr int ROUNDS = 10;
static constexpr unsigned long ROUND_MS = 100;
static constexpr size_t MAX_SENSORS = 4;

SteamiBME280 bme280(Steami.wire());
SteamiWsenHids wsenHids(Steami.wire());
SteamiWsenPads wsenPads(Steami.wire());
SteamiLIS2MDL lis2mdl(Steami.wire());
SteamiISM330DL ism330dl(Steami.wire());

struct Thermometer {
    const char* name;
    bool (*begin)();
    float (*temperature)();
    void (*setOffset)(float offset);
};

static const Thermometer BME280_SENSOR = {
    "BME280", [] { return bme280.begin(); }, [] { return bme280.temperature(); },
    [](float offset) { bme280.setTemperatureOffset(offset); }};
static const Thermometer WSEN_HIDS_SENSOR = {
    "WSEN-HIDS", [] { return wsenHids.begin(); }, [] { return wsenHids.temperature(); },
    [](float offset) { wsenHids.setTemperatureOffset(offset); }};
static const Thermometer WSEN_PADS_SENSOR = {
    "WSEN-PADS", [] { return wsenPads.begin(); }, [] { return wsenPads.temperature(); },
    [](float offset) { wsenPads.setTemperatureOffset(offset); }};
static const Thermometer LIS2MDL_SENSOR = {
    "LIS2MDL", [] { return lis2mdl.begin(); }, [] { return lis2mdl.temperature(); },
    [](float offset) { lis2mdl.setTemperatureOffset(offset); }};
static const Thermometer ISM330DL_SENSOR = {
    "ISM330DL", [] { return ism330dl.begin(); },
    [] {
        float value = NAN;
        return ism330dl.temperature(value) ? value : NAN;
    },
    [](float offset) { ism330dl.setTemperatureOffset(offset); }};

// The sensors of the board, the reference first.
static const Thermometer* sensors[MAX_SENSORS];
static size_t sensorCount = 0;

static void listSensors() {
    sensorCount = 0;
    if (Steami.isV1c()) {
        sensors[sensorCount++] = &BME280_SENSOR;
    } else {
        sensors[sensorCount++] = &WSEN_HIDS_SENSOR;
        sensors[sensorCount++] = &WSEN_PADS_SENSOR;
    }
    sensors[sensorCount++] = &LIS2MDL_SENSOR;
    sensors[sensorCount++] = &ISM330DL_SENSOR;
}

// Reads the sensors in turn, several times, so that a drift of the board weighs on all of them.
static void measure(float (&averages)[MAX_SENSORS]) {
    for (float& average : averages) {
        average = 0.0f;
    }
    for (int round = 0; round < ROUNDS; round++) {
        for (size_t i = 0; i < sensorCount; i++) {
            const float value = sensors[i]->temperature();
            TEST_ASSERT_FALSE_MESSAGE(isnan(value), sensors[i]->name);
            averages[i] += value / ROUNDS;
        }
        delay(ROUND_MS);
    }
}

// Checks the spread of the averages. The message gives them all: which sensor is off matters more
// than the spread.
static void checkSpread(const char* when, const float (&averages)[MAX_SENSORS], float limit) {
    static char message[160];
    float low = averages[0];
    float high = averages[0];
    int length = snprintf(message, sizeof(message), "%s:", when);
    for (size_t i = 0; i < sensorCount; i++) {
        low = fminf(low, averages[i]);
        high = fmaxf(high, averages[i]);
        // In hundredths: the printf of the board has no %f.
        const long hundredths = lroundf(averages[i] * 100.0f);
        length += snprintf(message + length, sizeof(message) - length, " %s %s%ld.%02ld",
                           sensors[i]->name, hundredths < 0 ? "-" : "", labs(hundredths) / 100,
                           labs(hundredths) % 100);
    }
    TEST_MESSAGE(message);
    TEST_ASSERT_TRUE_MESSAGE(high - low < limit, message);
}

void setUp(void) {
    if (Steami.release() == SteamiRelease::UNKNOWN) {
        TEST_IGNORE_MESSAGE("the board release is unknown (build with -DSTEAMI_BOARD_V1x)");
    }
    listSensors();
    for (size_t i = 0; i < sensorCount; i++) {
        TEST_ASSERT_TRUE_MESSAGE(sensors[i]->begin(), sensors[i]->name);
        sensors[i]->setOffset(0.0f);
    }
    delay(200);  // the first samples of the LIS2MDL and of the ISM330DL
}

void tearDown(void) {}

void test_raw_temperatures_are_close() {
    float raw[MAX_SENSORS];
    measure(raw);

    TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(MIN_REFERENCE, raw[0]);
    TEST_ASSERT_LESS_OR_EQUAL_FLOAT(MAX_REFERENCE, raw[0]);
    checkSpread("raw", raw, MAX_SPREAD_RAW);
}

void test_offsets_align_the_sensors_on_the_reference() {
    float raw[MAX_SENSORS];
    measure(raw);

    for (size_t i = 1; i < sensorCount; i++) {
        sensors[i]->setOffset(raw[0] - raw[i]);
    }

    float aligned[MAX_SENSORS];
    measure(aligned);
    checkSpread("aligned", aligned, MAX_SPREAD_ALIGNED);
}

void setup() {
    delay(2000);

    UNITY_BEGIN();
    RUN_TEST(test_raw_temperatures_are_close);
    RUN_TEST(test_offsets_align_the_sensors_on_the_reference);
    UNITY_END();
}

void loop() {}
