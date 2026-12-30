// SPDX-License-Identifier: GPL-3.0-or-later
// Power module, ported from test_jacdac_powermodule_mock.py (micropython-steami-lib).

#include <math.h>
#include <unity.h>

#include "JacdacPowerModule.h"
#include "jacdac_test_bus.h"

using Packet = std::tuple<uint8_t, uint16_t, Bytes>;  // service index, register, payload

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

constexpr uint32_t POWER = 0x1FA4C95A;
enum : uint8_t { DISALLOWED, POWERING, OVERLOAD, OVERPROVISION };

/// The two devices of one Power module.
struct Bench {
    FakeJacdacLine line;
    FakeJacdacDevice a{"118bb46cb0c1ab67", {POWER}};
    FakeJacdacDevice b{"1647fc349a6a529e", {POWER}};
    Bench(uint8_t first, uint8_t second) {
        a.reg(0x181, {first});
        b.reg(0x181, {second});
        jacdacFresh(line);
        line.plug(a);
        line.plug(b);
    }
};

static void test_status_of_the_two_channels() {
    const struct {
        uint8_t first, second;
        const char* status;
    } CASES[] = {
        {POWERING, POWERING, "POWERING"},       {DISALLOWED, POWERING, "POWERING"},
        {POWERING, OVERLOAD, "OVERLOAD"},       {OVERPROVISION, DISALLOWED, "OVERPROVISION"},
        {DISALLOWED, DISALLOWED, "DISALLOWED"}, {9, 9, ""},
    };
    for (const auto& c : CASES) {
        Bench bench(c.first, c.second);
        TEST_ASSERT_EQUAL_STRING(c.status, JacdacPowerModule().status().c_str());
    }
}

static void test_one_module_is_two_devices_without_a_message() {
    Bench bench(POWERING, POWERING);
    JacdacPowerModule().status();
    TEST_ASSERT_EQUAL_STRING("", jacdacLogged().c_str());
}

static void test_an_overload_counts_once_on_either_channel() {
    for (int channel : {0, 1}) {
        Bench bench(POWERING, POWERING);
        JacdacPowerModule power;
        TEST_ASSERT_FALSE(power.wasOverloaded());
        bench.line.emit(channel ? bench.b : bench.a, 1, 0x03, {OVERLOAD});
        TEST_ASSERT_TRUE(power.wasOverloaded());
        TEST_ASSERT_FALSE(power.wasOverloaded());
    }
}

static void test_other_changes_are_not_overloads() {
    Bench bench(POWERING, POWERING);
    JacdacPowerModule power;
    power.status();
    bench.line.emit(bench.a, 1, 0x03, {POWERING});
    bench.line.emit(bench.a, 1, 0x03);
    bench.line.emit(bench.a, 1, 0x04, {OVERLOAD});
    TEST_ASSERT_FALSE(power.wasOverloaded());
}

static void test_a_channel_plugged_later_is_heard() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice a("118bb46cb0c1ab67", {POWER});
    FakeJacdacDevice b("1647fc349a6a529e", {POWER});
    line.plug(a);
    JacdacPowerModule power;
    power.wasOverloaded();
    line.plug(b);
    power.wasOverloaded();
    line.emit(b, 1, 0x03, {OVERLOAD});
    TEST_ASSERT_TRUE(power.wasOverloaded());
}

static void test_a_third_module_takes_the_place_of_an_absent_one() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice channels[] = {
        {"118bb46cb0c1ab67", {POWER}}, {"1647fc349a6a529e", {POWER}}, {"218bb46cb0c1ab67", {POWER}},
        {"2647fc349a6a529e", {POWER}}, {"318bb46cb0c1ab67", {POWER}}, {"3647fc349a6a529e", {POWER}},
    };
    JacdacPowerModule power;
    for (int i = 0; i < 6; i += 2) {
        channels[i].reg(0x181, {POWERING});
        channels[i + 1].reg(0x181, {POWERING});
        line.plug(channels[i]);
        line.plug(channels[i + 1]);
        TEST_ASSERT_EQUAL_STRING("POWERING", power.status().c_str());
        line.emit(channels[i + 1], 1, 0x03, {OVERLOAD});
        TEST_ASSERT_TRUE(power.wasOverloaded());
        line.unplug(channels[i]);
        line.unplug(channels[i + 1]);
        delay(3000);
        TEST_ASSERT_EQUAL_STRING("", power.status().c_str());
    }
    TEST_ASSERT_EQUAL_UINT32(4, Jacdac.subscriptionCount());
}

static void test_destruction_stops_the_listening() {
    Bench bench(POWERING, POWERING);
    {
        JacdacPowerModule power;
        power.status();
        power.status();
        TEST_ASSERT_EQUAL_UINT32(2, Jacdac.subscriptionCount());
    }
    TEST_ASSERT_EQUAL_UINT32(0, Jacdac.subscriptionCount());
}

static void test_missing_power_module() {
    FakeJacdacLine line;
    jacdacFresh(line);
    JacdacPowerModule power;
    TEST_ASSERT_EQUAL_STRING("", power.status().c_str());
    TEST_ASSERT_FALSE(power.wasOverloaded());
    TEST_ASSERT_EQUAL_STRING(
        "[STeaMi] Power module: not on the Jacdac bus, nor any module: "
        "check the charger of the Power module (J01)\n",
        jacdacLogged().c_str());
}

// A second object, local to a function: both hear the overload, and the first one still
// hears once the local one is destroyed.
static void test_two_objects_both_hear_an_overload() {
    Bench bench(POWERING, POWERING);
    JacdacPowerModule power;
    TEST_ASSERT_FALSE(power.wasOverloaded());
    {
        JacdacPowerModule local;
        TEST_ASSERT_FALSE(local.wasOverloaded());
        bench.line.emit(bench.a, 1, 0x03, {OVERLOAD});
        TEST_ASSERT_TRUE(local.wasOverloaded());
        TEST_ASSERT_TRUE(power.wasOverloaded());
    }
    bench.line.emit(bench.b, 1, 0x03, {OVERLOAD});
    TEST_ASSERT_TRUE(power.wasOverloaded());
    TEST_ASSERT_EQUAL_UINT(2, Jacdac.subscriptionCount());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_status_of_the_two_channels);
    RUN_TEST(test_one_module_is_two_devices_without_a_message);
    RUN_TEST(test_an_overload_counts_once_on_either_channel);
    RUN_TEST(test_other_changes_are_not_overloads);
    RUN_TEST(test_a_channel_plugged_later_is_heard);
    RUN_TEST(test_a_third_module_takes_the_place_of_an_absent_one);
    RUN_TEST(test_destruction_stops_the_listening);
    RUN_TEST(test_missing_power_module);
    RUN_TEST(test_two_objects_both_hear_an_overload);
    return UNITY_END();
}
