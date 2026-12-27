// SPDX-License-Identifier: GPL-3.0-or-later
// Solar Sensor of the Climate Action Kit. No module was at hand: the fakes follow the Jacdac
// specification and the two reference firmwares of Microsoft (jacdac-c, jacdac-padauk).

#include <math.h>
#include <unity.h>

#include "JacdacSolarSensor.h"
#include "jacdac_test_bus.h"

constexpr uint32_t LIGHT_LEVEL = 0x17DC9A1C;

template <typename Device = FakeJacdacDevice>
static Device sensor(Bytes raw) {
    Device d("b1b2c3d4e5f60718", {LIGHT_LEVEL});
    d.reg(0x101, std::move(raw));
    return d;
}

static float readOnce(Bytes raw) {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor(std::move(raw));
    line.plug(fake);
    return JacdacSolarSensor().lightLevel();
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_dark_is_0_percent() {
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, readOnce({0x00, 0x00}));
}

static void test_full_light_is_100_percent() {
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 100.0f, readOnce({0xFF, 0xFF}));
}

static void test_values_in_between() {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, readOnce({0x00, 0x80}));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0015f, readOnce({0x01, 0x00}));  // the smallest step
}

// The frames of the specification, built apart from the library and from the fakes.
static void test_frames_byte_for_byte() {
    FakeJacdacLine line;
    jacdacFresh(line);
    ReplayJacdacSensor fake = sensor<ReplayJacdacSensor>({});
    fake.request = fakeJacdacHex("50410401b1b2c3d4e5f6071800010111");
    fake.answer = fakeJacdacHex("ea8f0800b1b2c3d4e5f607180201011166660000");
    line.plug(fake, false);
    fake.announced = true;  // announced here, not by the fake
    fake.lastAnnounce = millis();
    line.inject(fakeJacdacHex("acbf0c00b1b2c3d4e5f6071808000000110300001c9adc17"));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 40.0f, JacdacSolarSensor().lightLevel());
}

static void test_missing_sensor_gives_nan() {
    FakeJacdacLine line;
    jacdacFresh(line);
    TEST_ASSERT_TRUE(isnan(JacdacSolarSensor().lightLevel()));
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Solar sensor: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

static void test_unplugged_sensor_gives_nan_until_it_is_back() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({0x00, 0x80});
    line.plug(fake);
    JacdacSolarSensor s;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, s.lightLevel());
    line.unplug(fake);
    // Past the reply kept by get.
    delay(60);
    TEST_ASSERT_TRUE(isnan(s.lightLevel()));  // still in the table, but no answer
    delay(2500);
    TEST_ASSERT_TRUE(isnan(s.lightLevel()));
    TEST_ASSERT_FALSE(s.isConnected());
    line.plug(fake);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, s.lightLevel());
}

static void test_short_answer_gives_nan() {
    TEST_ASSERT_TRUE(isnan(readOnce({})));
    TEST_ASSERT_TRUE(isnan(readOnce({0x80})));
}

// jacdac-c: the first reading leaves before the first measure, and is a 0.
static void test_the_zero_sent_before_the_first_measure_is_not_given() {
    FakeJacdacLine line;
    jacdacFresh(line);
    ReferenceJacdacSensor fake = sensor<ReferenceJacdacSensor>({0x00, 0x80});
    fake.stale = {0, 0};
    line.plug(fake);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, JacdacSolarSensor().lightLevel());
}

// It tells that it is not ready: nothing is given in place of the measure, however long it takes.
static void test_a_slow_sensor_gives_nan_until_it_is_ready() {
    FakeJacdacLine line;
    jacdacFresh(line);
    ReferenceJacdacSensor fake = sensor<ReferenceJacdacSensor>({0x00, 0x80});
    fake.stale = {0, 0};
    fake.wakeMs = 900;
    line.plug(fake);
    JacdacSolarSensor s;
    TEST_ASSERT_TRUE(isnan(s.lightLevel()));  // gives up after 500 ms
    TEST_ASSERT_TRUE(s.isConnected());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, s.lightLevel());
}

// jacdac-padauk: always measuring, neither intensity nor status_code, only the acknowledgement.
static void test_a_sensor_without_status_is_read_without_a_long_wait() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({0x00, 0x80});
    line.plug(fake);
    JacdacSolarSensor s;
    const uint32_t before = millis();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, s.lightLevel());
    TEST_ASSERT_LESS_THAN_UINT32(500, millis() - before);
    const uint32_t second = millis();
    s.lightLevel();
    TEST_ASSERT_LESS_THAN_UINT32(20, millis() - second);
}

// The bus only compares services: a Light Sensor of the kit A is a light level sensor too.
static void test_two_light_level_modules_are_taken_in_the_order_of_their_ids() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice solar = sensor({0x00, 0x80});
    FakeJacdacDevice light("e031165675cb77ef", {LIGHT_LEVEL});
    light.reg(0x101, {0xFF, 0xFF});
    line.plug(light);
    line.plug(solar);
    line.announceAll();
    JacdacSolarSensor first(0);
    JacdacSolarSensor second(1);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, first.lightLevel());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, second.lightLevel());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_dark_is_0_percent);
    RUN_TEST(test_full_light_is_100_percent);
    RUN_TEST(test_values_in_between);
    RUN_TEST(test_frames_byte_for_byte);
    RUN_TEST(test_missing_sensor_gives_nan);
    RUN_TEST(test_unplugged_sensor_gives_nan_until_it_is_back);
    RUN_TEST(test_short_answer_gives_nan);
    RUN_TEST(test_the_zero_sent_before_the_first_measure_is_not_given);
    RUN_TEST(test_a_slow_sensor_gives_nan_until_it_is_ready);
    RUN_TEST(test_a_sensor_without_status_is_read_without_a_long_wait);
    RUN_TEST(test_two_light_level_modules_are_taken_in_the_order_of_their_ids);
    return UNITY_END();
}
