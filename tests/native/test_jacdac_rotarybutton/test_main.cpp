// SPDX-License-Identifier: GPL-3.0-or-later
// Rotary Button, ported from test_jacdac_rotarybutton_mock.py (micropython-steami-lib).

#include <math.h>
#include <unity.h>

#include "JacdacButtons.h"
#include "jacdac_test_bus.h"

constexpr uint32_t BUTTON = 0x1473A263;
constexpr uint32_t ROTARY = 0x10FA29C9;
constexpr uint8_t DOWN = 0x01;
constexpr uint8_t UP = 0x02;

static Bytes i32(int32_t v) {
    return fakeJacdacU32(static_cast<uint32_t>(v));
}

static FakeJacdacDevice rotary(const char* id = "f09666b4eb3f157c", int32_t position = 0) {
    FakeJacdacDevice d(id, {ROTARY, BUTTON});
    d.reg(0x101, i32(position), 1);
    d.reg(0x101, {0, 0}, 2);
    return d;
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_position_is_signed_clicks() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = rotary("f09666b4eb3f157c", 22);
    line.plug(fake);
    JacdacRotaryButton knob;
    TEST_ASSERT_EQUAL_FLOAT(22, knob.position());
    fake.reg(0x101, i32(-3), 1);
    delay(60);  // past the reply kept by get
    TEST_ASSERT_EQUAL_FLOAT(-3, knob.position());
}

static void test_rotary_press_counted() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = rotary();
    line.plug(fake);
    JacdacRotaryButton knob;
    knob.isConnected();
    line.emit(fake, 2, DOWN);
    line.emit(fake, 2, UP, {0x2C, 0x01, 0, 0});
    TEST_ASSERT_TRUE(knob.wasPressed());
    TEST_ASSERT_TRUE(knob.wasReleased());
    TEST_ASSERT_EQUAL_INT(1, knob.getPresses());
    TEST_ASSERT_FALSE(knob.isPressed());
}

static void test_missing_rotary() {
    FakeJacdacLine line;
    jacdacFresh(line);
    JacdacRotaryButton knob;
    TEST_ASSERT_TRUE(isnan(knob.position()));
    TEST_ASSERT_FALSE(knob.wasPressed());
    TEST_ASSERT_EQUAL_INT(0, knob.getPresses());
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Rotary button: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

static void test_keycap_and_rotary_side_by_side() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice keycap("0a00000000000001", {BUTTON});
    keycap.reg(0x101, {0, 0});
    FakeJacdacDevice knobDevice = rotary("0b00000000000002", 5);
    line.plug(keycap);
    line.plug(knobDevice);
    TEST_ASSERT_EQUAL_STRING("0a00000000000001", JacdacKeycapButton().deviceId().c_str());
    JacdacRotaryButton knob;
    TEST_ASSERT_EQUAL_STRING("0b00000000000002", knob.deviceId().c_str());
    TEST_ASSERT_EQUAL_FLOAT(5, knob.position());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_position_is_signed_clicks);
    RUN_TEST(test_rotary_press_counted);
    RUN_TEST(test_missing_rotary);
    RUN_TEST(test_keycap_and_rotary_side_by_side);
    return UNITY_END();
}
