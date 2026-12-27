// SPDX-License-Identifier: GPL-3.0-or-later
// Moisture Sensor of the Climate Action Kit. No module was at hand: the fakes follow the Jacdac
// specification and the two reference firmwares of Microsoft (jacdac-c, jacdac-padauk).

#include <math.h>
#include <unity.h>

#include "JacdacMoistureSensor.h"
#include "jacdac_test_bus.h"

constexpr uint32_t SOIL_MOISTURE = 0x1D4AA3B3;

template <typename Device = FakeJacdacDevice>
static Device sensor(Bytes raw) {
    Device d("a1b2c3d4e5f60718", {SOIL_MOISTURE});
    d.reg(0x101, std::move(raw));
    return d;
}

static float readOnce(Bytes raw) {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor(std::move(raw));
    line.plug(fake);
    return JacdacMoistureSensor().moisture();
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_dry_is_0_percent() {
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, readOnce({0x00, 0x00}));
}

static void test_wet_is_100_percent() {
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
    fake.request = fakeJacdacHex("00760401a1b2c3d4e5f6071800010111");
    fake.answer = fakeJacdacHex("87f10800a1b2c3d4e5f6071802010111856b0000");
    line.plug(fake, false);
    fake.announced = true;  // announced here, not by the fake
    fake.lastAnnounce = millis();
    line.inject(fakeJacdacHex("54a20c00a1b2c3d4e5f607180800000011030000b3a34a1d"));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 42.0f, JacdacMoistureSensor().moisture());
}

static void test_missing_sensor_gives_nan() {
    FakeJacdacLine line;
    jacdacFresh(line);
    TEST_ASSERT_TRUE(isnan(JacdacMoistureSensor().moisture()));
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Moisture sensor: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

static void test_unplugged_sensor_gives_nan_until_it_is_back() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({0x00, 0x80});
    line.plug(fake);
    JacdacMoistureSensor s;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, s.moisture());
    line.unplug(fake);
    // Past the reply kept by get.
    delay(60);
    TEST_ASSERT_TRUE(isnan(s.moisture()));  // still in the table, but no answer
    delay(2500);
    TEST_ASSERT_TRUE(isnan(s.moisture()));
    TEST_ASSERT_FALSE(s.isConnected());
    line.plug(fake);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, s.moisture());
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
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, JacdacMoistureSensor().moisture());
}

// It tells that it is not ready: nothing is given in place of the measure, however long it takes.
static void test_a_slow_sensor_gives_nan_until_it_is_ready() {
    FakeJacdacLine line;
    jacdacFresh(line);
    ReferenceJacdacSensor fake = sensor<ReferenceJacdacSensor>({0x00, 0x80});
    fake.stale = {0, 0};
    fake.wakeMs = 900;
    line.plug(fake);
    JacdacMoistureSensor s;
    TEST_ASSERT_TRUE(isnan(s.moisture()));  // gives up after 500 ms
    TEST_ASSERT_TRUE(s.isConnected());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, s.moisture());
}

// jacdac-padauk: always measuring, neither intensity nor status_code, only the acknowledgement.
static void test_a_sensor_without_status_is_read_without_a_long_wait() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({0x00, 0x80});
    line.plug(fake);
    JacdacMoistureSensor s;
    const uint32_t before = millis();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, s.moisture());
    TEST_ASSERT_LESS_THAN_UINT32(500, millis() - before);
    const uint32_t second = millis();
    s.moisture();
    TEST_ASSERT_LESS_THAN_UINT32(20, millis() - second);
}

static void test_not_implemented_is_not_taken_for_a_reading() {
    FakeJacdacLine line;
    jacdacFresh(line);
    ReferenceJacdacSensor fake("a1b2c3d4e5f60718", {SOIL_MOISTURE});  // no reading at all
    fake.woken[1] = 0;
    line.plug(fake);
    TEST_ASSERT_TRUE(isnan(JacdacMoistureSensor().moisture()));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_dry_is_0_percent);
    RUN_TEST(test_wet_is_100_percent);
    RUN_TEST(test_values_in_between);
    RUN_TEST(test_frames_byte_for_byte);
    RUN_TEST(test_missing_sensor_gives_nan);
    RUN_TEST(test_unplugged_sensor_gives_nan_until_it_is_back);
    RUN_TEST(test_short_answer_gives_nan);
    RUN_TEST(test_the_zero_sent_before_the_first_measure_is_not_given);
    RUN_TEST(test_a_slow_sensor_gives_nan_until_it_is_ready);
    RUN_TEST(test_a_sensor_without_status_is_read_without_a_long_wait);
    RUN_TEST(test_not_implemented_is_not_taken_for_a_reading);
    return UNITY_END();
}
