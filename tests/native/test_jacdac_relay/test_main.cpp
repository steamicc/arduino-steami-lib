// SPDX-License-Identifier: GPL-3.0-or-later
// Relay, ported from test_jacdac_relay_mock.py (micropython-steami-lib).

#include <math.h>
#include <unity.h>

#include "JacdacRelay.h"
#include "jacdac_test_bus.h"

using Packet = std::tuple<uint8_t, uint16_t, Bytes>;  // service index, register, payload

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static FakeJacdacDevice relay() {
    FakeJacdacDevice d("9ba06625e0c93969", {0x183FE656});
    d.reg(0x01, {0});
    return d;
}

static void test_on_and_off() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = relay();
    line.plug(fake);
    JacdacRelay output;
    output.on();
    TEST_ASSERT_TRUE(fake.writes.back() == Packet(1, 0x01, {1}));
    TEST_ASSERT_TRUE(output.isOn());
    output.off();
    TEST_ASSERT_TRUE(fake.writes.back() == Packet(1, 0x01, {0}));
    TEST_ASSERT_FALSE(output.isOn());
}

// A get reuses a reply younger than 50 ms, but not across a set of the same register.
static void test_is_on_follows_on_and_off_at_once() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = relay();
    FakeJacdacDevice power("118bb46cb0c1ab67", {0x1FA4C95A});
    line.plug(power);
    line.plug(fake);
    JacdacRelay output;
    TEST_ASSERT_FALSE(output.isOn());
    const uint32_t t0 = millis();
    output.on();
    TEST_ASSERT_TRUE(output.isOn());
    output.off();
    TEST_ASSERT_FALSE(output.isOn());
    output.on();
    TEST_ASSERT_TRUE(output.isOn());
    TEST_ASSERT_EQUAL_UINT32(t0, millis());  // all in the same millisecond
}

static void test_a_restarted_relay_stays_open() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = relay();
    fake.restarts = 5;
    line.plug(fake);
    JacdacRelay output;
    output.on();
    fake.restarts = 1;
    fake.reg(0x01, {0});
    fake.writes.clear();
    line.announceAll();
    TEST_ASSERT_FALSE(output.isOn());
    TEST_ASSERT_EQUAL_UINT32(0, fake.writes.size());
}

static void test_hint_without_a_power_module() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = relay();
    line.plug(fake);
    JacdacRelay output;
    output.on();
    output.off();
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Relay: plug in the Jacdac Power module (J05)\n",
                             jacdacLogged().c_str());
}

static void test_no_hint_for_the_breakout_board() {
    FakeJacdacLine line;
    jacdacFresh(line);
    constexpr uint32_t SERVO = 0x12FC9103;
    FakeJacdacDevice board("3f1f0b2c5d7e9a11", {SERVO, SERVO, SERVO, 0x183FE656});
    line.plug(board);
    JacdacRelay().on();
    TEST_ASSERT_EQUAL_UINT32(1, board.writes.size());
    TEST_ASSERT_EQUAL_UINT8(4, std::get<0>(board.writes[0]));  // the relay comes last
    TEST_ASSERT_EQUAL_STRING("", jacdacLogged().c_str());      // the board has its own supply
}

static void test_no_hint_with_a_power_module() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = relay();
    FakeJacdacDevice power("118bb46cb0c1ab67", {0x1FA4C95A});
    line.plug(power);
    line.plug(fake);
    JacdacRelay().on();
    TEST_ASSERT_EQUAL_STRING("", jacdacLogged().c_str());
}

static void test_missing_relay() {
    FakeJacdacLine line;
    jacdacFresh(line);
    JacdacRelay output;
    output.on();
    output.off();
    TEST_ASSERT_FALSE(output.isOn());
    TEST_ASSERT_EQUAL_STRING(
        "[STeaMi] Relay: not on the Jacdac bus, nor any module: "
        "check the charger of the Power module (J01)\n",
        jacdacLogged().c_str());
}

// The background writes again what a ring, a strip or a servo was told. Never a relay: it would
// switch a circuit on long after the sketch asked, maybe once the sketch has ended.
static void test_a_restarted_relay_stays_open_in_the_background() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = relay();
    fake.restarts = 5;
    line.plug(fake);
    JacdacRelay output;
    output.on();
    TEST_ASSERT_EQUAL_UINT32(1, fake.writes.size());
    jacdacSleep(1200);
    fake.restarts = 1;
    fake.reg(0x01, {0});
    fake.writes.clear();
    line.announceAll();
    jacdacSleep(5000);
    TEST_ASSERT_EQUAL_UINT32(0, fake.writes.size());
    TEST_ASSERT_EQUAL_UINT32(0, fake.commands.size());
    line.unplug(fake);  // nor when it is plugged back
    jacdacSleep(2500);
    line.plug(fake);
    jacdacSleep(5000);
    TEST_ASSERT_EQUAL_UINT32(0, fake.writes.size());
    TEST_ASSERT_EQUAL_UINT32(0, fake.commands.size());
    TEST_ASSERT_FALSE(Jacdac.replayDue());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_on_and_off);
    RUN_TEST(test_is_on_follows_on_and_off_at_once);
    RUN_TEST(test_a_restarted_relay_stays_open);
    RUN_TEST(test_hint_without_a_power_module);
    RUN_TEST(test_no_hint_for_the_breakout_board);
    RUN_TEST(test_no_hint_with_a_power_module);
    RUN_TEST(test_missing_relay);
    RUN_TEST(test_a_restarted_relay_stays_open_in_the_background);
    return UNITY_END();
}
