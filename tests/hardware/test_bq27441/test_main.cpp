// SPDX-License-Identifier: GPL-3.0-or-later

/*
 * Hardware unit validation for the BQ27441 fuel gauge on real STeaMi
 * silicon.
 *
 * The plausibility windows mirror the MicroPython sister project
 * (tests/scenarios/bq27441.yaml) — they're wide enough to pass on a
 * board with any reasonable Li-Po state and tight enough to flag a
 * bus / register-decoding regression.
 */

// Connect a battery to the board first: without one the BQ27441 does not answer, and every test is
// ignored. The gauge of a V1c with its battery also went silent twice, for an unknown reason
// (arduino-steami-lib#633): the message of the tests gives the state of the bus at the first
// silence of the run.

#include <Arduino.h>
#include <SteamiBQ27441.h>
#include <SteamiBoard.h>
#include <unity.h>

#include "driver_checks.h"

SteamiBQ27441 sensor(Steami.wire());

static uint8_t probe(uint8_t address) {
    TwoWire& bus = Steami.wire();
    bus.beginTransmission(address);
    return bus.endTransmission();
}

// What the bus looked like at the first silence of the run. It goes in the message of the test:
// PlatformIO hides the other lines unless it is verbose.
static char silence[160];

// Only reads: the levels come first, before any other traffic, then the other chips.
static const char* describeSilence(uint8_t error, uint16_t id) {
    if (silence[0] != '\0') {
        return silence;
    }
    const int sda = digitalRead(I2C_INT_SDA);
    const int scl = digitalRead(I2C_INT_SCL);
    int length = snprintf(silence, sizeof(silence),
                          "silent gauge: is a battery connected? At %lu ms error %u, id 0x%04X, "
                          "SDA %d, SCL %d, others:",
                          static_cast<unsigned long>(millis()), error, id, sda, scl);
    for (uint8_t address = 0x08; address < 0x78; address++) {
        if (address != BQ27441_I2C_ADDRESS && probe(address) == 0 &&
            length < static_cast<int>(sizeof(silence)) - 5) {
            length += snprintf(silence + length, sizeof(silence) - length, " 0x%02X", address);
        }
    }
    return silence;
}

void setUp(void) {
    const uint8_t error = probe(BQ27441_I2C_ADDRESS);
    if (error != 0) {
        TEST_IGNORE_MESSAGE(describeSilence(error, 0));
    }
    const uint16_t id = sensor.deviceId();
    if (id != BQ27441_DEVICE_ID) {
        TEST_FAIL_MESSAGE(describeSilence(error, id));
    }
    sensor.begin();
}

void tearDown(void) {}

void test_bq27441_begin() {
    check_begin(sensor);
}

void test_bq27441_device_id() {
    check_who_am_i(sensor, BQ27441_DEVICE_ID);
}

void test_bq27441_voltage_in_plausible_range() {
    check_read_plausible(sensor, &SteamiBQ27441::voltageMv, static_cast<uint16_t>(3000),
                         static_cast<uint16_t>(4300));
}

void test_bq27441_state_of_charge_in_valid_range() {
    check_read_plausible(sensor, &SteamiBQ27441::stateOfCharge, static_cast<uint8_t>(0),
                         static_cast<uint8_t>(100));
}

void test_bq27441_state_of_health_in_valid_range() {
    check_read_plausible(sensor, &SteamiBQ27441::stateOfHealth, static_cast<uint8_t>(0),
                         static_cast<uint8_t>(100));
}

void test_bq27441_capacity_remaining_positive() {
    check_read_plausible(sensor, &SteamiBQ27441::capacityRemaining, static_cast<uint16_t>(0),
                         static_cast<uint16_t>(2000));
}

void test_bq27441_capacity_full_positive() {
    check_read_plausible(sensor, &SteamiBQ27441::capacityFull, static_cast<uint16_t>(100),
                         static_cast<uint16_t>(2000));
}

void test_bq27441_battery_temperature_in_plausible_range() {
    // 0–50 °C covers typical indoor classroom/lab usage plus warm-board
    // self-heating margin, matching the env-sensor suites.
    float t = sensor.temperature();
    TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(0.0f, t);
    TEST_ASSERT_LESS_OR_EQUAL_FLOAT(50.0f, t);
}

// Each write ends with a soft reset of the gauge, which takes 1 s to 3 s to start again and refuses
// a new session for 4 s: the next write waits for it. Last, with the capacity of begin() at the
// end.
void test_bq27441_two_capacities_in_a_row() {
    const auto design = SteamiBQ27441::CapacityMeasureType::DESIGN;
    TEST_ASSERT_TRUE(sensor.setCapacity(1000));
    TEST_ASSERT_EQUAL(1000, sensor.capacity(design));
    TEST_ASSERT_TRUE(sensor.setCapacity(650));
    TEST_ASSERT_EQUAL(650, sensor.capacity(design));
}

void setup() {
    delay(2000);

    UNITY_BEGIN();
    RUN_TEST(test_bq27441_begin);
    RUN_TEST(test_bq27441_device_id);
    RUN_TEST(test_bq27441_voltage_in_plausible_range);
    RUN_TEST(test_bq27441_state_of_charge_in_valid_range);
    RUN_TEST(test_bq27441_state_of_health_in_valid_range);
    RUN_TEST(test_bq27441_capacity_remaining_positive);
    RUN_TEST(test_bq27441_capacity_full_positive);
    RUN_TEST(test_bq27441_battery_temperature_in_plausible_range);
    RUN_TEST(test_bq27441_two_capacities_in_a_row);
    UNITY_END();
}

void loop() {}
