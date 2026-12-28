// SPDX-License-Identifier: GPL-3.0-or-later
// Haptic Output, ported from test_jacdac_haptic_mock.py (micropython-steami-lib).

#include <math.h>
#include <unity.h>

#include "JacdacHaptic.h"
#include "jacdac_test_bus.h"

using Packet = std::tuple<uint8_t, uint16_t, Bytes>;  // service index, register, payload

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static FakeJacdacDevice haptic() {
    return FakeJacdacDevice("3d6aed685a7fb179", {0x183FC4A2});
}

static Bytes vibration(float ms, float percent) {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = haptic();
    line.plug(fake);
    JacdacHaptic().vibrate(ms, percent);
    TEST_ASSERT_EQUAL_UINT32(1, fake.commands.size());
    TEST_ASSERT_EQUAL_UINT8(1, std::get<0>(fake.commands[0]));
    TEST_ASSERT_EQUAL_HEX16(0x80, std::get<1>(fake.commands[0]));
    return std::get<2>(fake.commands[0]);
}

static void test_a_short_vibration() {
    TEST_ASSERT_TRUE(vibration(400, 100) == (Bytes{50, 255}));
}

static void test_full_strength_by_default() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = haptic();
    line.plug(fake);
    JacdacHaptic().vibrate(400);
    TEST_ASSERT_TRUE(std::get<2>(fake.commands.at(0)) == (Bytes{50, 255}));
}

static void test_the_strength_is_a_percentage() {
    TEST_ASSERT_TRUE(vibration(80, 50) == (Bytes{10, 128}));
    TEST_ASSERT_TRUE(vibration(80, 300) == (Bytes{10, 255}));
}

static void test_a_long_vibration_has_several_steps() {
    TEST_ASSERT_TRUE(vibration(3000, 100) == (Bytes{255, 255, 120, 255}));
}

static void test_ten_seconds_at_most() {
    TEST_ASSERT_TRUE(vibration(60000, 100) ==
                     (Bytes{255, 255, 255, 255, 255, 255, 255, 255, 230, 255}));
}

static void test_a_very_short_vibration_is_one_step() {
    TEST_ASSERT_TRUE(vibration(1, 100) == (Bytes{1, 255}));
}

static void test_zero_stops() {
    TEST_ASSERT_TRUE(vibration(0, 100).empty());
    TEST_ASSERT_TRUE(vibration(-5, 100).empty());
    TEST_ASSERT_TRUE(vibration(400, 0).empty());
}

static void test_nan_is_ignored() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = haptic();
    line.plug(fake);
    JacdacHaptic motor;
    motor.vibrate(NAN);
    motor.vibrate(400, NAN);
    TEST_ASSERT_EQUAL_UINT32(0, fake.commands.size());
}

static void test_no_power_hint() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = haptic();
    line.plug(fake);
    JacdacHaptic().vibrate(100);
    TEST_ASSERT_EQUAL_STRING("", jacdacLogged().c_str());
}

static void test_missing_haptic() {
    FakeJacdacLine line;
    jacdacFresh(line);
    JacdacHaptic().vibrate(400);
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Haptic: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

// A vibration is a moment, not a state: a module that restarts stays still.
static void test_a_restarted_haptic_does_not_vibrate_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = haptic();
    fake.restarts = 5;
    line.plug(fake);
    JacdacHaptic motor;
    motor.vibrate(400);
    TEST_ASSERT_EQUAL_UINT32(1, fake.commands.size());
    fake.restarts = 1;
    line.announceAll();
    TEST_ASSERT_TRUE(motor.isConnected());
    TEST_ASSERT_EQUAL_UINT32(1, fake.commands.size());
    TEST_ASSERT_EQUAL_UINT32(0, fake.writes.size());
}

// Nor in the background, where a ring, a strip or a servo get what they were told again.
static void test_a_restarted_haptic_does_not_vibrate_again_in_the_background() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = haptic();
    fake.restarts = 5;
    line.plug(fake);
    JacdacHaptic motor;
    motor.vibrate(400);
    TEST_ASSERT_EQUAL_UINT32(1, fake.commands.size());
    jacdacSleep(1200);
    fake.restarts = 1;
    fake.commands.clear();
    line.announceAll();
    jacdacSleep(5000);
    TEST_ASSERT_EQUAL_UINT32(0, fake.commands.size());
    TEST_ASSERT_EQUAL_UINT32(0, fake.writes.size());
    line.unplug(fake);  // nor when it is plugged back
    jacdacSleep(2500);
    line.plug(fake);
    jacdacSleep(5000);
    TEST_ASSERT_EQUAL_UINT32(0, fake.commands.size());
    TEST_ASSERT_EQUAL_UINT32(0, fake.writes.size());
    TEST_ASSERT_FALSE(Jacdac.replayDue());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_a_short_vibration);
    RUN_TEST(test_full_strength_by_default);
    RUN_TEST(test_the_strength_is_a_percentage);
    RUN_TEST(test_a_long_vibration_has_several_steps);
    RUN_TEST(test_ten_seconds_at_most);
    RUN_TEST(test_a_very_short_vibration_is_one_step);
    RUN_TEST(test_zero_stops);
    RUN_TEST(test_nan_is_ignored);
    RUN_TEST(test_no_power_hint);
    RUN_TEST(test_missing_haptic);
    RUN_TEST(test_a_restarted_haptic_does_not_vibrate_again);
    RUN_TEST(test_a_restarted_haptic_does_not_vibrate_again_in_the_background);
    return UNITY_END();
}
