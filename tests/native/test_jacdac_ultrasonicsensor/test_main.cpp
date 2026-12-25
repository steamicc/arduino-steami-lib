// SPDX-License-Identifier: GPL-3.0-or-later
// Ultrasonic Sensor of the kit B, ported from test_jacdac_ultrasonicsensor_mock.py
// (micropython-steami-lib). It has the service of the Sonar Sensor.

#include <math.h>
#include <unity.h>

#include "JacdacSonarSensor.h"
#include "JacdacUltrasonicSensor.h"
#include "jacdac_test_bus.h"

constexpr uint32_t DISTANCE = 0x141A6B8A;

static FakeJacdacDevice sensor(const char* id = "b1b2c3d4e5f60718",
                               Bytes raw = {0x00, 0x80, 0x00, 0x00}) {
    FakeJacdacDevice d(id, {DISTANCE});
    d.reg(0x101, std::move(raw));
    return d;
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_distance_is_in_centimetres() {
    const struct {
        Bytes raw;
        float cm;
    } cases[] = {{{0x00, 0x80, 0x00, 0x00}, 50.0f},
                 {{0x00, 0x00, 0x04, 0x00}, 400.0f},
                 {{0x1F, 0x05, 0x00, 0x00}, 2.0f}};
    for (const auto& c : cases) {
        FakeJacdacLine line;
        jacdacFresh(line);
        FakeJacdacDevice fake = sensor("b1b2c3d4e5f60718", c.raw);
        line.plug(fake);
        TEST_ASSERT_FLOAT_WITHIN(0.01f, c.cm, JacdacUltrasonicSensor().distance());
    }
}

static void test_missing_sensor_gives_nan() {
    FakeJacdacLine line;
    jacdacFresh(line);
    TEST_ASSERT_TRUE(isnan(JacdacUltrasonicSensor().distance()));
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Ultrasonic sensor: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

// What the module of the kit does on the STeaMi: it appears, then says nothing more.
static void test_silent_sensor_gives_nan() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor();
    line.plug(fake);
    JacdacUltrasonicSensor s;
    s.isConnected();
    fake.silent = true;
    TEST_ASSERT_TRUE(isnan(s.distance()));
}

static void test_short_answer_gives_nan() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor("b1b2c3d4e5f60718", {0x00, 0x80});
    line.plug(fake);
    TEST_ASSERT_TRUE(isnan(JacdacUltrasonicSensor().distance()));
}

static void test_a_sleeping_sensor_is_woken() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake("b1b2c3d4e5f60718", {DISTANCE});
    fake.reg(0x101, {0x00, 0x80, 0x00, 0x00});
    line.plug(fake);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, JacdacUltrasonicSensor().distance());
}

// The same service class: each object holds its own module, whatever the class that reads it.
static void test_a_sonar_and_an_ultrasonic_object_take_different_modules() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice near = sensor("aa00000000000001", {0x00, 0x80, 0x00, 0x00});
    FakeJacdacDevice far = sensor("bb00000000000002", {0x00, 0x00, 0x01, 0x00});
    line.plug(near);
    line.plug(far);
    JacdacSonarSensor sonar;
    JacdacUltrasonicSensor ultrasonic;
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", sonar.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", ultrasonic.deviceId().c_str());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, sonar.distance());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, ultrasonic.distance());
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", sonar.deviceId().c_str());
}

static void test_the_only_module_is_not_taken_from_the_object_that_holds_it() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor();
    line.plug(fake);
    JacdacSonarSensor sonar;
    JacdacUltrasonicSensor ultrasonic;
    TEST_ASSERT_TRUE(sonar.isConnected());
    TEST_ASSERT_FALSE(ultrasonic.isConnected());
    TEST_ASSERT_TRUE(sonar.isConnected());
    line.unplug(fake);  // gone from the bus, and not asked for meanwhile
    delay(2500);
    Jacdac.poll();
    TEST_ASSERT_EQUAL_UINT8(0, Jacdac.deviceCount());  // forgotten
    line.plug(fake);
    TEST_ASSERT_FALSE(ultrasonic.isConnected());
    TEST_ASSERT_TRUE(sonar.isConnected());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_distance_is_in_centimetres);
    RUN_TEST(test_missing_sensor_gives_nan);
    RUN_TEST(test_silent_sensor_gives_nan);
    RUN_TEST(test_short_answer_gives_nan);
    RUN_TEST(test_a_sleeping_sensor_is_woken);
    RUN_TEST(test_a_sonar_and_an_ultrasonic_object_take_different_modules);
    RUN_TEST(test_the_only_module_is_not_taken_from_the_object_that_holds_it);
    return UNITY_END();
}
