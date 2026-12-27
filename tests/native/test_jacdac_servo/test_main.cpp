// SPDX-License-Identifier: GPL-3.0-or-later
// Servo, ported from test_jacdac_servo_mock.py (micropython-steami-lib).

#include <math.h>
#include <unity.h>

#include "JacdacServo.h"
#include "jacdac_test_bus.h"

using Packet = std::tuple<uint8_t, uint16_t, Bytes>;  // service index, register, payload

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

constexpr uint32_t SERVO = 0x12FC9103;

static Packet angle(uint8_t index, int32_t raw) {
    return Packet(index, 0x02, fakeJacdacU32(static_cast<uint32_t>(raw)));
}

static Packet enabled(uint8_t index) {
    return Packet(index, 0x01, {1});
}

struct Bench {
    FakeJacdacLine line;
    FakeJacdacDevice fake;
    FakeJacdacDevice power{"118bb46cb0c1ab67", {0x1FA4C95A}};
    explicit Bench(std::vector<uint32_t> services = {SERVO, SERVO})
        : fake("614274d67b1755c5", std::move(services)) {
        jacdacFresh(line);
        line.plug(power);
        line.plug(fake);
    }
};

static void test_the_angle_is_sent_before_the_output_is_enabled() {
    Bench bench;
    JacdacServo servo;
    servo.setAngle(90);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 90 * 65536), enabled(1)}));
    servo.setAngle(45.5f);  // already enabled
    TEST_ASSERT_EQUAL_UINT32(3, bench.fake.writes.size());
    TEST_ASSERT_TRUE(bench.fake.writes.back() == angle(1, 2981888));
}

static void test_each_output_is_a_service() {
    Bench bench;
    JacdacServo first(0, 1);
    JacdacServo second(0, 2);
    first.setAngle(10);
    second.setAngle(20);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 10 * 65536), enabled(1),
                                                               angle(2, 20 * 65536), enabled(2)}));
    TEST_ASSERT_EQUAL_STRING("", jacdacLogged().c_str());
}

static void test_another_service_before_the_outputs() {
    Bench bench({0x1421BAC7, SERVO, SERVO});
    JacdacServo(0, 2).setAngle(0);
    TEST_ASSERT_TRUE(bench.fake.writes.at(0) == angle(3, 0));
}

static void test_out_of_range_angles_are_limited() {
    Bench bench;
    JacdacServo servo;
    servo.setAngle(1000);
    TEST_ASSERT_TRUE(bench.fake.writes.at(0) == angle(1, 360 * 65536));
    servo.setAngle(-1000);
    TEST_ASSERT_TRUE(bench.fake.writes.back() == angle(1, -360 * 65536));
}

static void test_a_missing_output_is_told_once() {
    Bench bench({SERVO});
    JacdacServo servo(0, 2);
    servo.setAngle(90);
    servo.setAngle(90);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Servo: no output 2 on this module (J06)\n",
                             jacdacLogged().c_str());
}

static void test_an_impossible_output_does_nothing() {
    for (int output : {0, 3, -1}) {
        Bench bench;
        JacdacServo(0, output).setAngle(90);
        TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
        TEST_ASSERT_TRUE(jacdacLogged().find("(J06)") != std::string::npos);
    }
}

static void test_a_restarted_module_is_enabled_again() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo(0, 2);
    servo.setAngle(90);
    bench.fake.restarts = 1;
    bench.fake.writes.clear();
    bench.line.announceAll();
    servo.setAngle(30);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(2, 30 * 65536), enabled(2)}));
}

static void test_the_output_is_enabled_again_without_an_acknowledgement() {
    Bench bench;
    JacdacServo servo;
    bench.fake.acks = false;
    servo.setAngle(90);
    bench.fake.acks = true;
    bench.fake.writes.clear();
    servo.setAngle(30);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1)}));
}

static void test_nan_is_ignored() {
    Bench bench;
    JacdacServo().setAngle(NAN);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
}

static void test_hint_without_a_power_module() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake("614274d67b1755c5", {SERVO, SERVO});
    line.plug(fake);
    JacdacServo().setAngle(90);
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Servo: plug in the Jacdac Power module (J05)\n",
                             jacdacLogged().c_str());
}

static void test_missing_servo() {
    FakeJacdacLine line;
    jacdacFresh(line);
    JacdacServo().setAngle(90);
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Servo: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

// -- the angle comes back after a restart

static void restart(Bench& bench) {
    bench.fake.restarts = 5;  // a real restart each time: the counter climbs, then falls
    bench.line.announceAll();
    bench.fake.restarts = 1;
    bench.fake.writes.clear();
    bench.line.announceAll();
}

static void test_a_restart_sets_the_angle_again_before_enabling() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo(0, 2);
    servo.setAngle(30);
    restart(bench);
    TEST_ASSERT_TRUE(servo.isConnected());
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(2, 30 * 65536), enabled(2)}));
    servo.isConnected();  // once
    TEST_ASSERT_EQUAL_UINT32(2, bench.fake.writes.size());
    servo.setAngle(40);  // and it knows the output is on
    TEST_ASSERT_EQUAL_UINT32(3, bench.fake.writes.size());
    TEST_ASSERT_TRUE(bench.fake.writes.back() == angle(2, 40 * 65536));
}

static void test_a_restart_moves_nothing_before_a_first_angle() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo;
    servo.isConnected();
    restart(bench);
    servo.isConnected();
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
}

static void test_a_new_angle_after_a_restart_is_sent_alone() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo;
    servo.setAngle(90);
    restart(bench);
    servo.setAngle(30);  // the arm does not go to 90 first
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1)}));
}

static void test_a_new_object_moves_nothing_again() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo().setAngle(90);
    restart(bench);
    JacdacServo servo;
    TEST_ASSERT_TRUE(servo.isConnected());
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
}

// Another module took the place of the first one: its arm was never told an angle.
static void test_a_replacement_module_is_not_moved() {
    Bench bench;
    JacdacServo servo;
    servo.setAngle(90);
    bench.line.unplug(bench.fake);
    delay(2001);
    FakeJacdacDevice other("a1b2c3d4e5f60718", {SERVO, SERVO});
    other.restarts = 5;
    bench.line.plug(other);
    TEST_ASSERT_TRUE(servo.isConnected());
    TEST_ASSERT_EQUAL_UINT32(0, other.writes.size());
    other.restarts = 1;  // and its restarts move nothing either
    bench.line.announceAll();
    TEST_ASSERT_TRUE(servo.isConnected());
    TEST_ASSERT_EQUAL_UINT32(0, other.writes.size());
}

static bool has(const std::vector<Packet>& writes, const Packet& packet) {
    for (const Packet& w : writes) {
        if (w == packet) {
            return true;
        }
    }
    return false;
}

static void test_an_angle_not_acknowledged_is_set_again_at_the_next_call() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo;
    servo.setAngle(30);
    restart(bench);
    bench.fake.writes.clear();
    bench.fake.acks = false;
    servo.isConnected();
    // Not enabled on an angle that may not be there.
    TEST_ASSERT_FALSE(has(bench.fake.writes, enabled(1)));
    bench.fake.acks = true;
    bench.fake.writes.clear();
    servo.isConnected();
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1)}));
}

static void test_unacked_new_angle_after_a_restart_is_set_again() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo;
    servo.setAngle(30);
    restart(bench);
    bench.fake.acks = false;
    servo.setAngle(90);  // the module just restarted does not acknowledge it
    TEST_ASSERT_FALSE(has(bench.fake.writes, enabled(1)));
    bench.fake.acks = true;
    bench.fake.writes.clear();
    servo.isConnected();
    const std::vector<Packet> expected = {angle(1, 90 * 65536), enabled(1)};
    TEST_ASSERT_TRUE(bench.fake.writes == expected);  // not left configured with its output off
    servo.isConnected();
    TEST_ASSERT_TRUE(bench.fake.writes == expected);
}

static void test_a_new_angle_asked_without_the_module_forgets_the_old_one() {
    Bench bench;
    JacdacServo servo;
    servo.setAngle(30);
    bench.line.unplug(bench.fake);
    delay(2001);
    servo.setAngle(90);  // lost: no module
    bench.fake.writes.clear();
    bench.line.plug(bench.fake);
    TEST_ASSERT_TRUE(servo.isConnected());
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());  // not to an angle already replaced
}

static void test_angle_is_set_again_on_the_same_module_plugged_back() {
    Bench bench;
    JacdacServo servo;
    servo.setAngle(30);
    bench.line.unplug(bench.fake);
    delay(2001);
    TEST_ASSERT_FALSE(servo.isConnected());
    bench.fake.writes.clear();
    bench.line.plug(bench.fake);
    TEST_ASSERT_TRUE(servo.isConnected());
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1)}));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_angle_is_sent_before_the_output_is_enabled);
    RUN_TEST(test_each_output_is_a_service);
    RUN_TEST(test_another_service_before_the_outputs);
    RUN_TEST(test_out_of_range_angles_are_limited);
    RUN_TEST(test_a_missing_output_is_told_once);
    RUN_TEST(test_an_impossible_output_does_nothing);
    RUN_TEST(test_a_restarted_module_is_enabled_again);
    RUN_TEST(test_the_output_is_enabled_again_without_an_acknowledgement);
    RUN_TEST(test_nan_is_ignored);
    RUN_TEST(test_hint_without_a_power_module);
    RUN_TEST(test_missing_servo);
    RUN_TEST(test_a_restart_sets_the_angle_again_before_enabling);
    RUN_TEST(test_a_restart_moves_nothing_before_a_first_angle);
    RUN_TEST(test_a_new_angle_after_a_restart_is_sent_alone);
    RUN_TEST(test_a_new_object_moves_nothing_again);
    RUN_TEST(test_a_replacement_module_is_not_moved);
    RUN_TEST(test_an_angle_not_acknowledged_is_set_again_at_the_next_call);
    RUN_TEST(test_unacked_new_angle_after_a_restart_is_set_again);
    RUN_TEST(test_a_new_angle_asked_without_the_module_forgets_the_old_one);
    RUN_TEST(test_angle_is_set_again_on_the_same_module_plugged_back);
    return UNITY_END();
}
