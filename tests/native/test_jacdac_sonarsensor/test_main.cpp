// SPDX-License-Identifier: GPL-3.0-or-later
// Sonar Sensor of the Climate Action Kit. No module was at hand: the fakes follow the Jacdac
// specification and the two reference firmwares of Microsoft (jacdac-c, jacdac-padauk).

#include <math.h>
#include <unity.h>

#include "JacdacSonarSensor.h"
#include "jacdac_test_bus.h"

constexpr uint32_t DISTANCE = 0x141A6B8A;

template <typename Device = FakeJacdacDevice>
static Device sensor(Bytes raw) {
    Device d("c1b2c3d4e5f60718", {DISTANCE});
    d.reg(0x101, std::move(raw));
    return d;
}

static float readOnce(Bytes raw) {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor(std::move(raw));
    line.plug(fake);
    return JacdacSonarSensor().distance();
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_distance_is_in_centimetres() {
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 100.0f, readOnce({0x00, 0x00, 0x01, 0x00}));  // 1 m
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 50.0f, readOnce({0x00, 0x80, 0x00, 0x00}));   // 0.5 m
}

static void test_ends_of_the_typical_range_of_the_service() {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 2.0f, readOnce({0x1F, 0x05, 0x00, 0x00}));     // 0.02 m
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 400.0f, readOnce({0x00, 0x00, 0x04, 0x00}));  // 4 m
}

static void test_ends_of_the_register() {
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, readOnce({0, 0, 0, 0}));
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 6553600.0f, readOnce({0xFF, 0xFF, 0xFF, 0xFF}));  // unsigned
}

// The frames of the specification, built apart from the library and from the fakes.
static void test_frames_byte_for_byte() {
    FakeJacdacLine line;
    jacdacFresh(line);
    ReplayJacdacSensor fake = sensor<ReplayJacdacSensor>({});
    fake.request = fakeJacdacHex("e0c50401c1b2c3d4e5f6071800010111");
    fake.answer = fakeJacdacHex("cd8a0800c1b2c3d4e5f607180401011100800000");
    line.plug(fake, false);
    fake.announced = true;  // announced here, not by the fake
    fake.lastAnnounce = millis();
    line.inject(fakeJacdacHex("c1060c00c1b2c3d4e5f6071808000000110300008a6b1a14"));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, JacdacSonarSensor().distance());
}

static void test_missing_sensor_gives_nan() {
    FakeJacdacLine line;
    jacdacFresh(line);
    TEST_ASSERT_TRUE(isnan(JacdacSonarSensor().distance()));
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Sonar sensor: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

static void test_unplugged_sensor_gives_nan_until_it_is_back() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({0x00, 0x80, 0x00, 0x00});
    line.plug(fake);
    JacdacSonarSensor s;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, s.distance());
    line.unplug(fake);
    // Past the reply kept by get.
    delay(60);
    TEST_ASSERT_TRUE(isnan(s.distance()));  // still in the table, but no answer
    delay(2500);
    TEST_ASSERT_TRUE(isnan(s.distance()));
    TEST_ASSERT_FALSE(s.isConnected());
    line.plug(fake);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, s.distance());
}

static void test_short_answer_gives_nan() {
    TEST_ASSERT_TRUE(isnan(readOnce({})));
    TEST_ASSERT_TRUE(isnan(readOnce({0x00, 0x80})));
    TEST_ASSERT_TRUE(isnan(readOnce({0x00, 0x80, 0x00})));
}

// jacdac-c: the first reading leaves before the first measure, and is a 0.
static void test_the_zero_sent_before_the_first_measure_is_not_given() {
    FakeJacdacLine line;
    jacdacFresh(line);
    ReferenceJacdacSensor fake = sensor<ReferenceJacdacSensor>({0x00, 0x80, 0x00, 0x00});
    fake.stale = {0, 0, 0, 0};
    line.plug(fake);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, JacdacSonarSensor().distance());
}

// It tells that it is not ready: nothing is given in place of the measure, however long it takes.
static void test_a_slow_sensor_gives_nan_until_it_is_ready() {
    FakeJacdacLine line;
    jacdacFresh(line);
    ReferenceJacdacSensor fake = sensor<ReferenceJacdacSensor>({0x00, 0x80, 0x00, 0x00});
    fake.stale = {0, 0, 0, 0};
    fake.wakeMs = 900;
    line.plug(fake);
    JacdacSonarSensor s;
    TEST_ASSERT_TRUE(isnan(s.distance()));  // gives up after 500 ms
    TEST_ASSERT_TRUE(s.isConnected());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, s.distance());
}

// jacdac-padauk: always measuring, neither intensity nor status_code, only the acknowledgement.
static void test_a_sensor_without_status_is_read_without_a_long_wait() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({0x00, 0x80, 0x00, 0x00});
    line.plug(fake);
    JacdacSonarSensor s;
    const uint32_t before = millis();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, s.distance());
    TEST_ASSERT_LESS_THAN_UINT32(500, millis() - before);
    const uint32_t second = millis();
    s.distance();
    TEST_ASSERT_LESS_THAN_UINT32(20, millis() - second);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_distance_is_in_centimetres);
    RUN_TEST(test_ends_of_the_typical_range_of_the_service);
    RUN_TEST(test_ends_of_the_register);
    RUN_TEST(test_frames_byte_for_byte);
    RUN_TEST(test_missing_sensor_gives_nan);
    RUN_TEST(test_unplugged_sensor_gives_nan_until_it_is_back);
    RUN_TEST(test_short_answer_gives_nan);
    RUN_TEST(test_the_zero_sent_before_the_first_measure_is_not_given);
    RUN_TEST(test_a_slow_sensor_gives_nan_until_it_is_ready);
    RUN_TEST(test_a_sensor_without_status_is_read_without_a_long_wait);
    return UNITY_END();
}
