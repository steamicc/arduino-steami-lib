// SPDX-License-Identifier: GPL-3.0-or-later
// Env Sensor, and the wake-up of the sensors of the kit B, ported from
// test_jacdac_envsensor_mock.py and test_jacdac_sensor_mock.py (micropython-steami-lib).

#include <math.h>
#include <unity.h>

#include <algorithm>

#include "JacdacEnvSensor.h"
#include "JacdacMoistureSensor.h"
#include "JacdacPhSensor.h"
#include "JacdacSolarSensor.h"
#include "JacdacSonarSensor.h"
#include "JacdacUltrasonicSensor.h"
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

// A sensor as SleepingJacdacSensor, whose status is lost when `mute`.
struct MuteJacdacSensor : SleepingJacdacSensor {
    bool mute = false;
    using SleepingJacdacSensor::SleepingJacdacSensor;
    std::vector<Bytes> handle(const Bytes& data) override {
        if (mute && data[14] == 0x03 && data[15] == 0x11) {
            return {};
        }
        return SleepingJacdacSensor::handle(data);
    }
};

// Issue #763: read before its announce, a sensor that sleeps again gave 0.
template <typename Sensor>
static void readAcrossARestart(std::vector<uint32_t> classes, const Bytes& raw,
                               float (Sensor::*read)(), float value) {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake("87381adbcb37e695", classes);
    for (size_t i = 1; i <= classes.size(); i++) {
        fake.reg(0x101, raw, static_cast<uint8_t>(i));
    }
    fake.stale = Bytes(raw.size(), 0);
    fake.restarts = 5;
    line.plug(fake);
    Sensor module;
    TEST_ASSERT_FLOAT_WITHIN(0.001f, value, (module.*read)());
    delay(60);  // past the reply kept by get
    fake.restart();
    fake.writes.clear();
    fake.lastAnnounce = millis();                               // its announce comes in 500 ms
    TEST_ASSERT_FLOAT_WITHIN(0.001f, value, (module.*read)());  // woken by the call
    TEST_ASSERT_EQUAL_INT(1, wakeUps(fake));
    delay(1000);  // the announce
    TEST_ASSERT_FLOAT_WITHIN(0.001f, value, (module.*read)());
    TEST_ASSERT_EQUAL_INT(1, wakeUps(fake));  // not woken twice
}

static void test_zero_of_a_restarted_sensor_is_no_measure() {
    readAcrossARestart<JacdacEnvSensor>({0x1421BAC7, 0x16C810B8}, {0x00, 0x54, 0x00, 0x00},
                                        &JacdacEnvSensor::temperature, 21);
    readAcrossARestart<JacdacEnvSensor>({0x1421BAC7, 0x16C810B8}, {0x00, 0xC8, 0x00, 0x00},
                                        &JacdacEnvSensor::humidity, 50);
    readAcrossARestart<JacdacUltrasonicSensor>({0x141A6B8A}, {0x00, 0x80, 0x00, 0x00},
                                               &JacdacUltrasonicSensor::distance, 50);
    readAcrossARestart<JacdacSonarSensor>({0x141A6B8A}, {0x00, 0x80, 0x00, 0x00},
                                          &JacdacSonarSensor::distance, 50);
    readAcrossARestart<JacdacMoistureSensor>({0x1D4AA3B3}, {0xFF, 0xFF},
                                             &JacdacMoistureSensor::moisture, 100);
    readAcrossARestart<JacdacPhSensor>({0x1E9778C5}, {0x00, 0x70}, &JacdacPhSensor::ph, 7);
    readAcrossARestart<JacdacSolarSensor>({0x17DC9A1C}, {0xFF, 0xFF},
                                          &JacdacSolarSensor::lightLevel, 100);
}

static void test_zeros_of_a_sensor_that_does_not_wake_are_no_measure() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.stale = {0, 0, 0, 0};
    line.plug(fake);
    JacdacEnvSensor env;
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 20.5f, env.temperature());
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 40.0f, env.humidity());
    delay(60);
    fake.restart();
    fake.wakeMs = 60000;
    TEST_ASSERT_TRUE(isnan(env.temperature()));
    TEST_ASSERT_TRUE(isnan(env.humidity()));
}

static void test_zero_of_a_sensor_awake_is_a_measure() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor();
    fake.reg(0x101, {0, 0, 0, 0}, 1);  // 0 degree
    line.plug(fake);
    JacdacEnvSensor env;
    TEST_ASSERT_EQUAL_FLOAT(0, env.temperature());
    delay(60);
    TEST_ASSERT_EQUAL_FLOAT(0, env.temperature());
    TEST_ASSERT_EQUAL_INT(1, wakeUps(fake));
}

// Nothing is asked for ever: each unanswered question would hold the sketch 90 ms.
static void test_zero_of_a_sensor_without_a_status_is_a_measure() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake("87381adbcb37e695", {0x1D4AA3B3});
    fake.reg(0x101, {0, 0});
    line.plug(fake);
    JacdacMoistureSensor soil;
    TEST_ASSERT_EQUAL_FLOAT(0, soil.moisture());
    delay(60);
    const uint32_t before = millis();
    TEST_ASSERT_EQUAL_FLOAT(0, soil.moisture());
    TEST_ASSERT_LESS_THAN_UINT32(30, millis() - before);
}

static void test_zero_with_a_lost_status_is_no_measure() {
    FakeJacdacLine line;
    jacdacFresh(line);
    MuteJacdacSensor fake("87381adbcb37e695", {0x141A6B8A});
    fake.reg(0x101, {0x00, 0x80, 0x00, 0x00});
    fake.stale = {0, 0, 0, 0};
    line.plug(fake);
    JacdacUltrasonicSensor module;
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 50, module.distance());
    delay(60);
    fake.restart();
    fake.mute = true;
    TEST_ASSERT_TRUE(isnan(module.distance()));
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
    RUN_TEST(test_zero_of_a_restarted_sensor_is_no_measure);
    RUN_TEST(test_zeros_of_a_sensor_that_does_not_wake_are_no_measure);
    RUN_TEST(test_zero_of_a_sensor_awake_is_a_measure);
    RUN_TEST(test_zero_of_a_sensor_without_a_status_is_a_measure);
    RUN_TEST(test_zero_with_a_lost_status_is_no_measure);
    return UNITY_END();
}
