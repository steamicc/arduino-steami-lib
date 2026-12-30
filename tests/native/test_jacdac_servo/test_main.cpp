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

/// The Breakout Board of the Climate Action Kit: three servos, then the relay of its pump. It has
/// its own supply, so nothing asks for the Power module.
static void test_the_three_outputs_of_the_breakout_board() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice board("614274d67b1755c5", {SERVO, SERVO, SERVO, 0x183FE656});
    line.plug(board);
    for (uint8_t output : {1, 2, 3}) {
        board.writes.clear();
        JacdacServo(0, output).setAngle(200);
        TEST_ASSERT_TRUE(board.writes ==
                         (std::vector<Packet>{angle(output, 200 * 65536), enabled(output)}));
    }
    TEST_ASSERT_EQUAL_STRING("", jacdacLogged().c_str());
}

static void test_missing_servo() {
    FakeJacdacLine line;
    jacdacFresh(line);
    JacdacServo().setAngle(90);
    TEST_ASSERT_EQUAL_STRING(
        "[STeaMi] Servo: not on the Jacdac bus, nor any module: "
        "check the charger of the Power module (J01)\n",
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

// -- and in the background, without a call of the sketch

static void test_a_restart_sets_the_angle_again_without_a_call() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo(0, 2);
    servo.setAngle(30);
    jacdacSleep(1200);
    restart(bench);
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(2, 30 * 65536), enabled(2)}));
    jacdacSleep(3000);  // once
    TEST_ASSERT_EQUAL_UINT32(2, bench.fake.writes.size());
}

static void test_the_background_moves_both_outputs() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo first(0, 1);
    JacdacServo second(0, 2);
    first.setAngle(10);
    second.setAngle(20);
    restart(bench);
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 10 * 65536), enabled(1),
                                                               angle(2, 20 * 65536), enabled(2)}));
}

static void test_the_background_moves_nothing_before_a_first_angle() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo;
    servo.isConnected();
    restart(bench);
    jacdacSleep(1200);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
}

static void test_the_background_moves_nothing_once_the_object_is_gone() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    {
        JacdacServo servo;
        servo.setAngle(90);
        restart(bench);
        Jacdac.poll();  // the restart is seen, the angle is queued
    }
    jacdacSleep(1200);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
}

// What the sketch asks after the restart wins: the old angle queued does not come after it.
static void test_a_new_angle_after_a_restart_is_not_followed_by_the_old_one() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo;
    servo.setAngle(90);
    restart(bench);
    Jacdac.poll();  // the restart is seen, the old angle is queued
    delay(100);
    TEST_ASSERT_TRUE(Jacdac.replayDue());
    servo.setAngle(30);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1)}));
    jacdacSleep(1200);
    TEST_ASSERT_EQUAL_UINT32(2, bench.fake.writes.size());
}

// Another module in its place: its arm was never told an angle, in the background either.
static void test_the_background_leaves_a_replacement_module_alone() {
    Bench bench;
    JacdacServo servo;
    servo.setAngle(90);
    bench.line.unplug(bench.fake);
    FakeJacdacDevice other("a1b2c3d4e5f60718", {SERVO, SERVO});
    other.restarts = 5;
    bench.line.plug(other);
    jacdacSleep(3000);
    other.restarts = 1;  // and its restarts move nothing either
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT32(0, other.writes.size());
    TEST_ASSERT_TRUE(servo.isConnected());
    bench.line.plug(bench.fake);  // the first one back, while the object uses the other
    bench.fake.writes.clear();
    jacdacSleep(1200);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
    TEST_ASSERT_EQUAL_UINT32(0, other.writes.size());
}

static void test_the_same_module_plugged_back_gets_its_angle_without_a_call() {
    Bench bench;
    JacdacServo servo;
    servo.setAngle(90);
    bench.line.unplug(bench.fake);
    jacdacSleep(2500);
    bench.fake.writes.clear();
    bench.line.plug(bench.fake);
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 90 * 65536), enabled(1)}));
}

static void test_the_background_forgets_an_angle_replaced_without_the_module() {
    Bench bench;
    JacdacServo servo;
    servo.setAngle(90);
    bench.line.unplug(bench.fake);
    jacdacSleep(2500);
    servo.setAngle(30);  // lost: no module
    bench.fake.writes.clear();
    bench.line.plug(bench.fake);
    jacdacSleep(1200);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
}

// -- the background: order, last value, what was not acknowledged

static void test_a_second_angle_is_still_followed_by_the_enabling() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo;
    servo.setAngle(10);
    servo.setAngle(30);  // the output is on already: only the angle is written
    restart(bench);
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1)}));
}

// Two objects for one output: one state for it, the last angle asked, written once.
static void test_two_objects_of_one_output_are_replayed_once_with_the_last_angle() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo a;
    JacdacServo b;
    a.setAngle(10);
    b.setAngle(90);
    restart(bench);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 90 * 65536), enabled(1)}));
    restart(bench);
    Jacdac.poll();
    TEST_ASSERT_TRUE(a.isConnected());  // the first object does not bring its old angle back
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
    TEST_ASSERT_TRUE(b.isConnected());
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 90 * 65536), enabled(1)}));
}

// Whatever the moment of the restart, the output is never switched on without its angle first.
static void test_no_enabling_without_the_angle_whenever_the_module_restarts() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo;
    servo.setAngle(30);
    restart(bench);
    for (int ms = 0; ms < 1200 && bench.fake.writes.empty(); ms++) {
        jacdacSleep(1);
    }
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 30 * 65536)}));
    restart(bench);  // before the enabling
    jacdacSleep(1900);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
    jacdacSleep(600);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1)}));
}

// A servo that restarts each time it moves (not enough current): three replays, then nothing
// until the sketch calls the object.
static void test_a_servo_that_keeps_restarting_is_replayed_three_times() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo;
    servo.setAngle(30);
    size_t moves = 0;
    restart(bench);
    for (int ms = 0; ms < 30000; ms++) {
        jacdacSleep(1);
        if (bench.fake.writes.size() == 2) {
            moves++;
            restart(bench);
        }
    }
    TEST_ASSERT_EQUAL_UINT32(JACDAC_REPLAY_ROW, moves);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
    servo.setAngle(40);  // a call of the object: counted anew
    restart(bench);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 40 * 65536), enabled(1)}));
}

// The call after the restart got its answers: the background has nothing left to write.
static void test_a_call_that_set_the_angle_leaves_nothing_to_the_background() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo;
    servo.setAngle(30);
    restart(bench);
    Jacdac.poll();  // the restart is seen, the angle is queued
    TEST_ASSERT_TRUE(servo.isConnected());
    TEST_ASSERT_EQUAL_UINT32(2, bench.fake.writes.size());
    TEST_ASSERT_FALSE(Jacdac.replayDue());
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT32(2, bench.fake.writes.size());
}

// The module is deaf right after its announce: the single call of the sketch gets no answer.
// The background sets the angle, then switches the output on.
static void test_a_call_without_an_answer_leaves_the_background_the_angle() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo;
    servo.setAngle(30);
    restart(bench);
    bench.fake.silent = true;
    servo.isConnected();
    bench.fake.silent = false;
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1)}));
}

// An angle that the module did not acknowledge is not set in the background: the frame of the
// angle could be lost again and the output switched on alone. The servo stays off until the
// next call, which tries again.
static void test_an_angle_not_acknowledged_is_not_set_in_the_background() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo;
    servo.isConnected();
    bench.fake.silent = true;
    servo.setAngle(30);
    bench.fake.silent = false;
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
    TEST_ASSERT_FALSE(Jacdac.replayDue());
    TEST_ASSERT_TRUE(servo.isConnected());
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1)}));
}

// The same when the next calls get no answer either, and when the module restarts: an angle
// that was never acknowledged is never written by the background.
static void test_an_angle_never_acknowledged_stays_out_of_the_background() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo;
    servo.isConnected();
    bench.fake.silent = true;
    servo.setAngle(30);
    servo.isConnected();  // tries again, no answer
    bench.fake.silent = false;
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
    restart(bench);
    bench.fake.silent = true;
    servo.isConnected();
    bench.fake.silent = false;
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
    TEST_ASSERT_TRUE(servo.isConnected());  // the next call that is heard
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1)}));
    restart(bench);  // acknowledged now: this restart is replayed
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1)}));
}

// A second angle that is not acknowledged takes the first one out of the background too: after
// a restart the arm is not sent back to an angle the sketch replaced.
static void test_a_new_angle_not_acknowledged_leaves_nothing_to_the_background() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo servo;
    servo.setAngle(30);
    bench.fake.writes.clear();
    bench.fake.silent = true;
    servo.setAngle(90);
    bench.fake.silent = false;
    jacdacSleep(1200);
    restart(bench);
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
}

/// A servo module that can lose the writes of one register of its first output.
struct DeafServo : FakeJacdacDevice {
    using FakeJacdacDevice::FakeJacdacDevice;
    uint8_t deaf = 0;
    std::vector<Bytes> handle(const Bytes& data) override {
        const bool lost = Bytes(data.begin() + 4, data.begin() + 12) == id && data[13] == 1 &&
                          data[14] == deaf && data[15] == 0x20;
        return deaf != 0 && lost ? std::vector<Bytes>{} : FakeJacdacDevice::handle(data);
    }
};

// A frame of the background is lost (no acknowledgement there): the output is on without its
// angle until the next call of the object, which writes both again with their answers.
static void test_an_angle_lost_in_the_background_is_set_at_the_next_call() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafServo fake("614274d67b1755c5", {SERVO, SERVO});
    fake.restarts = 5;
    line.plug(fake);
    JacdacServo servo;
    servo.setAngle(30);
    fake.restarts = 1;
    fake.writes.clear();
    fake.deaf = 0x02;
    line.announceAll();
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Packet>{enabled(1)}));
    fake.deaf = 0;
    fake.writes.clear();
    TEST_ASSERT_TRUE(servo.isConnected());
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1)}));
}

// The angle is acknowledged, the enabling is not: the background does not switch the output
// on by itself.
static void test_an_enabling_not_acknowledged_is_not_written_in_the_background() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafServo fake("614274d67b1755c5", {SERVO, SERVO});
    fake.restarts = 5;
    line.plug(fake);
    JacdacServo servo;
    fake.deaf = 0x01;
    servo.setAngle(30);
    fake.deaf = 0;
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Packet>{angle(1, 30 * 65536)}));
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Packet>{angle(1, 30 * 65536)}));
    fake.restarts = 1;  // nor after a restart: the output was never heard to be on
    fake.writes.clear();
    line.announceAll();
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT32(0, fake.writes.size());
    servo.setAngle(30);  // the next angle switches it on
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1)}));
}

// One object per output: the one destroyed takes its angle with it, the other one stays.
static void test_destroying_the_object_of_one_output_leaves_the_other() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo second(0, 2);
    second.setAngle(20);
    {
        JacdacServo first(0, 1);
        first.setAngle(10);
    }
    restart(bench);
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(2, 20 * 65536), enabled(2)}));
}

/// A servo class with a choose(), as the buttons have: to give the module back.
struct ChoosableServo : JacdacServo {
    bool choose(uint32_t timeoutMs) { return chooseByGesture("choose", timeoutMs); }
};

// choose() again on a live object gives its module back: its angle is not set there any more.
static void test_an_object_that_chooses_again_leaves_nothing_to_the_background() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    ChoosableServo servo;
    servo.setAngle(30);
    TEST_ASSERT_FALSE(servo.choose(50));  // a servo has no gesture: it times out
    restart(bench);
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
}

// The object went to a module without its output: the first module, plugged back, is not
// its module any more.
static void test_a_module_left_for_one_without_the_output_gets_nothing_back() {
    Bench bench;
    JacdacServo servo(0, 2);
    servo.setAngle(30);
    bench.line.unplug(bench.fake);
    jacdacSleep(2500);
    FakeJacdacDevice other("a1b2c3d4e5f60718", {SERVO});
    bench.line.plug(other);
    TEST_ASSERT_TRUE(servo.isConnected());  // on the other one, which has one output only
    bench.fake.writes.clear();
    bench.line.plug(bench.fake);
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
}

// Two objects on one output. The angle of the second one is not acknowledged (it may have
// arrived): the older angle of the first one is not the one to come back to. Nothing is replayed
// for that output, and the first object does not set its old angle at its next call.
static void test_an_angle_not_acknowledged_drops_the_angle_of_another_object() {
    Bench bench;
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacServo a;
    JacdacServo b;
    a.setAngle(30);
    bench.fake.silent = true;
    b.setAngle(90);
    bench.fake.silent = false;
    bench.fake.writes.clear();
    jacdacSleep(1200);
    restart(bench);
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
    TEST_ASSERT_TRUE(a.isConnected());
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
    TEST_ASSERT_TRUE(b.isConnected());  // the second one tries its angle again, with the answers
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 90 * 65536), enabled(1)}));
    restart(bench);
    jacdacSleep(3000);  // acknowledged: replayed from now on
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 90 * 65536), enabled(1)}));
}

// The same when the module took the angle of the second object and did not acknowledge the
// switching on: the arm is at the new angle, the old one does not come back.
static void test_an_enabling_not_acknowledged_drops_the_angle_of_another_object() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafServo fake("614274d67b1755c5", {SERVO, SERVO});
    fake.restarts = 5;
    line.plug(fake);
    JacdacServo a;
    JacdacServo b;
    a.setAngle(30);
    fake.deaf = 0x01;
    b.setAngle(90);
    fake.deaf = 0;
    fake.restarts = 1;
    fake.writes.clear();
    line.announceAll();
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT32(0, fake.writes.size());
}

// Two objects on one output, both bound to it. The module is unplugged and the second object
// asks an angle: lost, but the older angle of the first one is not the one to come back to.
// Plugged back, the output gets nothing until a call is acknowledged.
static void test_an_angle_asked_without_the_module_drops_the_angle_of_another_object() {
    Bench bench;
    JacdacServo a;
    JacdacServo b;
    TEST_ASSERT_TRUE(b.isConnected());
    a.setAngle(30);
    bench.line.unplug(bench.fake);
    jacdacSleep(2500);
    b.setAngle(90);  // lost: no module
    bench.fake.writes.clear();
    bench.line.plug(bench.fake);
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
    TEST_ASSERT_TRUE(a.isConnected());  // the first object does not bring its old angle back
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
    b.setAngle(90);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 90 * 65536), enabled(1)}));
    restart(bench);
    jacdacSleep(3000);  // acknowledged: replayed from now on
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 90 * 65536), enabled(1)}));
}

// The same for an object that was never bound, when one servo output only has an angle kept:
// it is the output meant.
static void test_an_angle_from_an_object_never_bound_drops_the_only_angle_kept() {
    Bench bench;
    JacdacServo a;
    a.setAngle(30);
    bench.line.unplug(bench.fake);
    jacdacSleep(2500);
    JacdacServo b;
    b.setAngle(90);  // lost: no module
    bench.fake.writes.clear();
    bench.line.plug(bench.fake);
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
    TEST_ASSERT_TRUE(a.isConnected());
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.writes.size());
}

// An object for another module, which is not on the bus, takes nothing out of a module that is
// there: its angle and its switching on are still written again after a restart.
static void test_an_angle_for_an_absent_module_leaves_a_module_that_is_there() {
    Bench bench;
    JacdacServo a(0);
    JacdacServo b(1);
    a.setAngle(30);
    b.setAngle(90);  // lost: there is no second servo module
    bench.fake.writes.clear();
    restart(bench);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1)}));
}

// An object never bound cannot tell which of two outputs it means: both keep their angle.
static void test_an_angle_from_an_object_never_bound_leaves_two_outputs_alone() {
    Bench bench;
    JacdacServo a(0, 1);
    JacdacServo c(0, 2);
    a.setAngle(30);
    c.setAngle(60);
    bench.line.unplug(bench.fake);
    jacdacSleep(2500);
    JacdacServo b;
    b.setAngle(90);  // lost: no module
    bench.fake.writes.clear();
    bench.line.plug(bench.fake);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(bench.fake.writes == (std::vector<Packet>{angle(1, 30 * 65536), enabled(1),
                                                               angle(2, 60 * 65536), enabled(2)}));
}

// An object bound to the other output of the module drops nothing of this one.
static void test_an_angle_asked_without_the_module_leaves_the_other_output() {
    Bench bench;
    JacdacServo a(0, 1);
    JacdacServo b(0, 2);
    TEST_ASSERT_TRUE(b.isConnected());
    a.setAngle(30);
    bench.line.unplug(bench.fake);
    jacdacSleep(2500);
    b.setAngle(90);  // lost: no module
    bench.fake.writes.clear();
    bench.line.plug(bench.fake);
    jacdacSleep(3000);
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
    RUN_TEST(test_the_three_outputs_of_the_breakout_board);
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
    RUN_TEST(test_a_restart_sets_the_angle_again_without_a_call);
    RUN_TEST(test_the_background_moves_both_outputs);
    RUN_TEST(test_the_background_moves_nothing_before_a_first_angle);
    RUN_TEST(test_the_background_moves_nothing_once_the_object_is_gone);
    RUN_TEST(test_a_new_angle_after_a_restart_is_not_followed_by_the_old_one);
    RUN_TEST(test_the_background_leaves_a_replacement_module_alone);
    RUN_TEST(test_the_same_module_plugged_back_gets_its_angle_without_a_call);
    RUN_TEST(test_the_background_forgets_an_angle_replaced_without_the_module);
    RUN_TEST(test_a_second_angle_is_still_followed_by_the_enabling);
    RUN_TEST(test_two_objects_of_one_output_are_replayed_once_with_the_last_angle);
    RUN_TEST(test_no_enabling_without_the_angle_whenever_the_module_restarts);
    RUN_TEST(test_a_servo_that_keeps_restarting_is_replayed_three_times);
    RUN_TEST(test_a_call_that_set_the_angle_leaves_nothing_to_the_background);
    RUN_TEST(test_a_call_without_an_answer_leaves_the_background_the_angle);
    RUN_TEST(test_an_angle_not_acknowledged_is_not_set_in_the_background);
    RUN_TEST(test_an_angle_never_acknowledged_stays_out_of_the_background);
    RUN_TEST(test_a_new_angle_not_acknowledged_leaves_nothing_to_the_background);
    RUN_TEST(test_an_enabling_not_acknowledged_is_not_written_in_the_background);
    RUN_TEST(test_an_angle_lost_in_the_background_is_set_at_the_next_call);
    RUN_TEST(test_destroying_the_object_of_one_output_leaves_the_other);
    RUN_TEST(test_an_object_that_chooses_again_leaves_nothing_to_the_background);
    RUN_TEST(test_a_module_left_for_one_without_the_output_gets_nothing_back);
    RUN_TEST(test_an_angle_not_acknowledged_drops_the_angle_of_another_object);
    RUN_TEST(test_an_enabling_not_acknowledged_drops_the_angle_of_another_object);
    RUN_TEST(test_an_angle_asked_without_the_module_drops_the_angle_of_another_object);
    RUN_TEST(test_an_angle_from_an_object_never_bound_drops_the_only_angle_kept);
    RUN_TEST(test_an_angle_for_an_absent_module_leaves_a_module_that_is_there);
    RUN_TEST(test_an_angle_from_an_object_never_bound_leaves_two_outputs_alone);
    RUN_TEST(test_an_angle_asked_without_the_module_leaves_the_other_output);
    return UNITY_END();
}
