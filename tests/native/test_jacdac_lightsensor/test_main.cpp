// SPDX-License-Identifier: GPL-3.0-or-later
// Light Sensor, ported from test_jacdac_lightsensor_mock.py (micropython-steami-lib).

#include <math.h>
#include <unity.h>

#include "JacdacLightSensor.h"
#include "jacdac_test_bus.h"

constexpr uint32_t LIGHT_LEVEL = 0x17DC9A1C;

static FakeJacdacDevice sensor(Bytes raw) {
    FakeJacdacDevice d("e031165675cb77ef", {LIGHT_LEVEL});
    d.reg(0x101, std::move(raw));
    return d;
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_light_level_in_percent() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({0x00, 0x80});
    line.plug(fake);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, JacdacLightSensor().lightLevel());
}

static void test_full_light_is_100() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({0xFF, 0xFF});
    line.plug(fake);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 100.0f, JacdacLightSensor().lightLevel());
}

static void test_missing_sensor_gives_nan() {
    FakeJacdacLine line;
    jacdacFresh(line);
    TEST_ASSERT_TRUE(isnan(JacdacLightSensor().lightLevel()));
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Light sensor: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

static void test_silent_sensor_gives_nan() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({0x00, 0x80});
    line.plug(fake);
    JacdacLightSensor light;
    light.isConnected();
    fake.silent = true;
    TEST_ASSERT_TRUE(isnan(light.lightLevel()));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_light_level_in_percent);
    RUN_TEST(test_full_light_is_100);
    RUN_TEST(test_missing_sensor_gives_nan);
    RUN_TEST(test_silent_sensor_gives_nan);
    return UNITY_END();
}
