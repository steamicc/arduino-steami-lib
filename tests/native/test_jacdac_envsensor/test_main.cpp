// SPDX-License-Identifier: GPL-3.0-or-later
// Env Sensor, and the wake-up of the sensors of the kit B, ported from
// test_jacdac_envsensor_mock.py and test_jacdac_sensor_mock.py (micropython-steami-lib).

#include <math.h>
#include <unity.h>

#include <algorithm>

#include "JacdacEnvSensor.h"
#include "jacdac_test_bus.h"

static SleepingJacdacSensor sensor() {
    SleepingJacdacSensor d("87381adbcb37e695", {0x1421BAC7, 0x16C810B8});
    d.reg(0x101, {0x00, 0x52, 0x00, 0x00}, 1);  // 20.5 degrees, i22.10
    d.reg(0x101, {0x00, 0xA0, 0x00, 0x00}, 2);  // 40 %, u22.10
    d.readyOnceAsked = true;
    return d;
}

static long wakeUps(const FakeJacdacDevice& d) {
    return std::count(d.writes.begin(), d.writes.end(),
                      std::make_tuple(uint8_t(1), uint16_t(0x001), Bytes{1}));
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_first_temperature_and_humidity_are_measured() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();  // asleep, it does not answer
    line.plug(fake);
    JacdacEnvSensor env;
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 20.5f, env.temperature());
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 40.0f, env.humidity());
}

static void test_temperature_below_zero() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.reg(0x101, {0x00, 0xEC, 0xFF, 0xFF}, 1);  // -5 degrees
    line.plug(fake);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -5.0f, JacdacEnvSensor().temperature());
}

static void test_the_sensor_is_woken_once() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    line.plug(fake);
    JacdacEnvSensor env;
    env.temperature();
    const uint32_t before = millis();
    env.temperature();
    env.humidity();
    TEST_ASSERT_EQUAL_INT(1, wakeUps(fake));
    TEST_ASSERT_LESS_THAN_UINT32(20, millis() - before);
}

static void test_a_restarted_sensor_is_woken_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.restarts = 5;
    line.plug(fake);
    JacdacEnvSensor env;
    env.temperature();
    fake.restart();
    line.announceAll();
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 20.5f, env.temperature());
    TEST_ASSERT_EQUAL_INT(2, wakeUps(fake));
}

static void test_a_sensor_that_never_wakes_does_not_block() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.stale = {0, 0, 0, 0};
    fake.wakeMs = 60000;
    line.plug(fake);
    JacdacEnvSensor env;
    const uint32_t before = millis();
    TEST_ASSERT_TRUE(isnan(env.temperature()));
    TEST_ASSERT_LESS_THAN_UINT32(1000, millis() - before);
    TEST_ASSERT_TRUE(isnan(env.humidity()));  // the second service, whose status was not asked
}

static void test_a_slow_sensor_is_waited_for_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.stale = {0, 0, 0, 0};
    fake.wakeMs = 900;
    line.plug(fake);
    JacdacEnvSensor env;
    TEST_ASSERT_TRUE(isnan(env.temperature()));  // gives up after 500 ms, and gives no zero
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 20.5f, env.temperature());
}

static void test_missing_sensor_gives_nan() {
    FakeJacdacLine line;
    jacdacFresh(line);
    JacdacEnvSensor env;
    TEST_ASSERT_TRUE(isnan(env.temperature()));
    TEST_ASSERT_TRUE(isnan(env.humidity()));
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Env sensor: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

static void test_silent_sensor_gives_nan() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    line.plug(fake);
    JacdacEnvSensor env;
    env.isConnected();
    fake.silent = true;
    TEST_ASSERT_TRUE(isnan(env.temperature()));
    TEST_ASSERT_TRUE(isnan(env.humidity()));
}

// Both services of the module are woken in the background, without a call of the sketch.
static void test_a_restarted_sensor_is_woken_without_a_call() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.restarts = 5;
    line.plug(fake);
    JacdacEnvSensor env;
    env.temperature();
    fake.restart();
    fake.writes.clear();
    line.announceAll();
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<std::tuple<uint8_t, uint16_t, Bytes>>{
                                        std::make_tuple(uint8_t(1), uint16_t(0x001), Bytes{1}),
                                        std::make_tuple(uint8_t(2), uint16_t(0x001), Bytes{1})}));
    TEST_ASSERT_TRUE(fake.awake(1));
    TEST_ASSERT_TRUE(fake.awake(2));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 20.5f, env.temperature());  // and the next call still works
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_first_temperature_and_humidity_are_measured);
    RUN_TEST(test_temperature_below_zero);
    RUN_TEST(test_the_sensor_is_woken_once);
    RUN_TEST(test_a_restarted_sensor_is_woken_again);
    RUN_TEST(test_a_sensor_that_never_wakes_does_not_block);
    RUN_TEST(test_a_slow_sensor_is_waited_for_again);
    RUN_TEST(test_missing_sensor_gives_nan);
    RUN_TEST(test_silent_sensor_gives_nan);
    RUN_TEST(test_a_restarted_sensor_is_woken_without_a_call);
    return UNITY_END();
}
