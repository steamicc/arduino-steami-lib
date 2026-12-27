// SPDX-License-Identifier: GPL-3.0-or-later
// pH Sensor of Forward Education. No module was at hand: the fakes follow the Jacdac
// specification and the two reference firmwares of Microsoft (jacdac-c, jacdac-padauk).

#include <math.h>
#include <unity.h>

#include "JacdacPhSensor.h"
#include "jacdac_test_bus.h"

constexpr uint32_t ACIDITY = 0x1E9778C5;

template <typename Device = FakeJacdacDevice>
static Device sensor(Bytes raw) {
    Device d("a1b2c3d4e5f60718", {ACIDITY});
    d.reg(0x101, std::move(raw));
    return d;
}

static float readOnce(Bytes raw) {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor(std::move(raw));
    line.plug(fake);
    return JacdacPhSensor().ph();
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_readings() {
    TEST_ASSERT_EQUAL_FLOAT(0.0f, readOnce({0x00, 0x00}));
    TEST_ASSERT_EQUAL_FLOAT(1.0f / 4096, readOnce({0x01, 0x00}));  // the smallest step
    TEST_ASSERT_EQUAL_FLOAT(4.0f, readOnce({0x00, 0x40}));
    TEST_ASSERT_EQUAL_FLOAT(7.0f, readOnce({0x00, 0x70}));
    TEST_ASSERT_EQUAL_FLOAT(10.5f, readOnce({0x00, 0xA8}));  // unsigned
    TEST_ASSERT_EQUAL_FLOAT(14.0f, readOnce({0x00, 0xE0}));
}

// The frames of the specification, built apart from the library and from the fakes.
static void test_frames_byte_for_byte() {
    FakeJacdacLine line;
    jacdacFresh(line);
    ReplayJacdacSensor fake = sensor<ReplayJacdacSensor>({});
    fake.request = fakeJacdacHex("00760401a1b2c3d4e5f6071800010111");
    fake.answer = fakeJacdacHex("aac90800a1b2c3d4e5f607180201011100680000");
    line.plug(fake, false);
    fake.announced = true;  // announced here, not by the fake
    fake.lastAnnounce = millis();
    line.inject(fakeJacdacHex("c5010c00a1b2c3d4e5f607180800000011030000c578971e"));
    TEST_ASSERT_EQUAL_FLOAT(6.5f, JacdacPhSensor().ph());
}

static void test_missing_sensor_gives_nan() {
    FakeJacdacLine line;
    jacdacFresh(line);
    TEST_ASSERT_TRUE(isnan(JacdacPhSensor().ph()));
    TEST_ASSERT_EQUAL_STRING("[STeaMi] pH sensor: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

static void test_unplugged_sensor_gives_nan_until_it_is_back() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({0x00, 0x70});
    line.plug(fake);
    JacdacPhSensor s;
    TEST_ASSERT_EQUAL_FLOAT(7.0f, s.ph());
    line.unplug(fake);
    // Past the reply kept by get.
    delay(60);
    TEST_ASSERT_TRUE(isnan(s.ph()));  // still in the table, but no answer
    delay(2500);
    TEST_ASSERT_TRUE(isnan(s.ph()));
    TEST_ASSERT_FALSE(s.isConnected());
    line.plug(fake);
    TEST_ASSERT_EQUAL_FLOAT(7.0f, s.ph());
}

static void test_short_answer_gives_nan() {
    TEST_ASSERT_TRUE(isnan(readOnce({})));
    TEST_ASSERT_TRUE(isnan(readOnce({0x70})));
}

// jacdac-c: the first reading leaves before the first measure, and is a 0: a very strong acid.
static void test_the_zero_sent_before_the_first_measure_is_not_given() {
    FakeJacdacLine line;
    jacdacFresh(line);
    ReferenceJacdacSensor fake = sensor<ReferenceJacdacSensor>({0x00, 0x70});
    fake.stale = {0, 0};
    line.plug(fake);
    TEST_ASSERT_EQUAL_FLOAT(7.0f, JacdacPhSensor().ph());
}

// It tells that it is not ready: nothing is given in place of the measure, however long it takes.
static void test_a_slow_sensor_gives_nan_until_it_is_ready() {
    FakeJacdacLine line;
    jacdacFresh(line);
    ReferenceJacdacSensor fake = sensor<ReferenceJacdacSensor>({0x00, 0x70});
    fake.stale = {0, 0};
    fake.wakeMs = 900;
    line.plug(fake);
    JacdacPhSensor s;
    TEST_ASSERT_TRUE(isnan(s.ph()));  // gives up after 500 ms
    TEST_ASSERT_TRUE(s.isConnected());
    TEST_ASSERT_EQUAL_FLOAT(7.0f, s.ph());
}

// jacdac-padauk: always measuring, neither intensity nor status_code, only the acknowledgement.
static void test_a_sensor_without_status_is_read_without_a_long_wait() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({0x00, 0x70});
    line.plug(fake);
    JacdacPhSensor s;
    const uint32_t before = millis();
    TEST_ASSERT_EQUAL_FLOAT(7.0f, s.ph());
    TEST_ASSERT_LESS_THAN_UINT32(500, millis() - before);
    const uint32_t second = millis();
    s.ph();
    TEST_ASSERT_LESS_THAN_UINT32(20, millis() - second);
}

static void test_not_implemented_is_not_taken_for_a_reading() {
    FakeJacdacLine line;
    jacdacFresh(line);
    ReferenceJacdacSensor fake("a1b2c3d4e5f60718", {ACIDITY});  // no reading at all
    fake.woken[1] = 0;
    line.plug(fake);
    TEST_ASSERT_TRUE(isnan(JacdacPhSensor().ph()));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_readings);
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
