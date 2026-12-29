// SPDX-License-Identifier: GPL-3.0-or-later
// Magnet Sensor, ported from test_jacdac_magnetsensor_mock.py (micropython-steami-lib).

#include <math.h>
#include <unity.h>

#include "JacdacMagnetSensor.h"
#include "jacdac_test_bus.h"

constexpr uint32_t MAGNETIC_FIELD_LEVEL = 0x12FE180F;
constexpr uint8_t ACTIVE = 0x01;
constexpr uint8_t INACTIVE = 0x02;

static FakeJacdacDevice magnet(Bytes strength = {0, 0}) {
    FakeJacdacDevice d("9fd8c3df4f628820", {MAGNETIC_FIELD_LEVEL});
    d.reg(0x101, std::move(strength));
    return d;
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_strength_percent() {
    const struct {
        Bytes raw;
        float percent;
    } cases[] = {
        {{0x00, 0x00}, 0.0f}, {{0x00, 0xC0}, 50.0f}, {{0x00, 0x40}, 50.0f}, {{0xFF, 0x7F}, 100.0f}};
    for (const auto& c : cases) {
        FakeJacdacLine line;
        jacdacFresh(line);
        FakeJacdacDevice fake = magnet(c.raw);
        line.plug(fake);
        TEST_ASSERT_FLOAT_WITHIN(0.01f, c.percent, JacdacMagnetSensor().strength());
    }
}

static void test_detected_follows_events() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = magnet();
    line.plug(fake);
    JacdacMagnetSensor sensor;
    TEST_ASSERT_FALSE(sensor.wasDetected());
    line.emit(fake, 1, ACTIVE);
    TEST_ASSERT_TRUE(sensor.isDetected());
    TEST_ASSERT_TRUE(sensor.wasDetected());
    TEST_ASSERT_FALSE(sensor.wasDetected());
    line.emit(fake, 1, INACTIVE);
    TEST_ASSERT_FALSE(sensor.isDetected());
}

static void test_detected_before_any_event() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = magnet({0xFF, 0x7F});
    line.plug(fake);
    JacdacMagnetSensor sensor;
    TEST_ASSERT_TRUE(sensor.isDetected());
    fake.reg(0x101, {0, 0});
    delay(60);  // past the reply kept by get
    TEST_ASSERT_FALSE(sensor.isDetected());
}

static void test_detected_from_the_module_threshold() {
    // Bench (k5b_magnet): the module sends "active" at about 19-20 %, read 0 below 12.5 %.
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = magnet({0x00, 0xE6});  // -6656: 20.3 %
    line.plug(fake);
    JacdacMagnetSensor sensor;
    TEST_ASSERT_TRUE(sensor.isDetected());
    fake.reg(0x101, {0x00, 0xF0});  // -4096: 12.5 %
    // Past the reply kept by get.
    delay(60);
    TEST_ASSERT_FALSE(sensor.isDetected());
}

static void test_missing_magnet() {
    FakeJacdacLine line;
    jacdacFresh(line);
    JacdacMagnetSensor sensor;
    TEST_ASSERT_TRUE(isnan(sensor.strength()));
    TEST_ASSERT_FALSE(sensor.isDetected());
    TEST_ASSERT_FALSE(sensor.wasDetected());
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Magnet sensor: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

// Heard before the announce of its restart: the late copy comes after the new configuration.
static void test_late_copy_after_a_restart_counts_once() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = magnet();
    fake.restarts = 5;
    line.plug(fake);
    JacdacMagnetSensor sensor;
    sensor.isConnected();
    delay(500);
    fake.restarts = 1;
    fake.counter = 0;
    const Bytes event = fake.event(1, ACTIVE);
    line.inject(event);
    TEST_ASSERT_TRUE(sensor.wasDetected());
    delay(60);
    line.announceAll();
    sensor.isConnected();  // configured again
    line.inject(event);
    TEST_ASSERT_FALSE(sensor.wasDetected());
}

// A service is heard by 4 objects at most: a fifth one gets the place of the first one destroyed.
static void test_a_fifth_object_hears_once_a_place_is_free() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = magnet();
    line.plug(fake);
    JacdacMagnetSensor others[3];
    JacdacMagnetSensor fifth;
    {
        JacdacMagnetSensor first;
        TEST_ASSERT_TRUE(first.isConnected());
        for (JacdacMagnetSensor& other : others) {
            TEST_ASSERT_TRUE(other.isConnected());
        }
        TEST_ASSERT_TRUE(fifth.isConnected());
        line.emit(fake, 1, ACTIVE);
        TEST_ASSERT_TRUE(first.wasDetected());
        TEST_ASSERT_FALSE(fifth.wasDetected());
    }
    TEST_ASSERT_FALSE(fifth.wasDetected());  // takes the place left
    line.emit(fake, 1, ACTIVE);
    TEST_ASSERT_TRUE(fifth.wasDetected());
}

static void test_destruction_stops_the_listening() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = magnet();
    line.plug(fake);
    {
        JacdacMagnetSensor sensor;
        sensor.isConnected();
        TEST_ASSERT_EQUAL_UINT32(1, Jacdac.subscriptionCount());
    }
    TEST_ASSERT_EQUAL_UINT32(0, Jacdac.subscriptionCount());
}

static void test_a_local_object_destroyed_leaves_the_first_one_hearing() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = magnet();
    line.plug(fake);
    JacdacMagnetSensor sensor;
    TEST_ASSERT_TRUE(sensor.isConnected());
    {
        JacdacMagnetSensor local;
        TEST_ASSERT_TRUE(local.isConnected());
    }
    line.emit(fake, 1, ACTIVE);
    TEST_ASSERT_TRUE(sensor.wasDetected());
    TEST_ASSERT_EQUAL_UINT32(1, Jacdac.subscriptionCount());
}

static void test_a_magnet_seen_by_a_sensor_unplugged_does_not_pass_to_the_next_one() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice first = magnet();
    FakeJacdacDevice second = magnet();
    second.id = fakeJacdacHex("aabbccdd00112233");
    line.plug(first);
    JacdacMagnetSensor sensor;
    TEST_ASSERT_TRUE(sensor.isConnected());
    line.emit(first, 1, ACTIVE);
    line.unplug(first);
    delay(2001);
    line.plug(second);
    TEST_ASSERT_FALSE(sensor.wasDetected());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_strength_percent);
    RUN_TEST(test_detected_follows_events);
    RUN_TEST(test_detected_before_any_event);
    RUN_TEST(test_detected_from_the_module_threshold);
    RUN_TEST(test_missing_magnet);
    RUN_TEST(test_late_copy_after_a_restart_counts_once);
    RUN_TEST(test_a_fifth_object_hears_once_a_place_is_free);
    RUN_TEST(test_destruction_stops_the_listening);
    RUN_TEST(test_a_local_object_destroyed_leaves_the_first_one_hearing);
    RUN_TEST(test_a_magnet_seen_by_a_sensor_unplugged_does_not_pass_to_the_next_one);
    return UNITY_END();
}
