// SPDX-License-Identifier: GPL-3.0-or-later
// Keycap Button, ported from test_jacdac_keycapbutton_mock.py (micropython-steami-lib).

#include <unity.h>

#include "JacdacButtons.h"
#include "jacdac_test_bus.h"

constexpr uint32_t BUTTON = 0x1473A263;
constexpr uint32_t ROTARY = 0x10FA29C9;
constexpr uint8_t DOWN = 0x01;
constexpr uint8_t UP = 0x02;
constexpr uint8_t HOLD = 0x81;

static FakeJacdacDevice keycap(const char* id = "5bed83affb0c5dae", Bytes pressure = {0, 0}) {
    FakeJacdacDevice d(id, {BUTTON});
    d.reg(0x101, std::move(pressure));
    return d;
}

static void press(FakeJacdacLine& line, FakeJacdacDevice& d, uint8_t index = 1) {
    line.emit(d, index, DOWN);
    line.emit(d, index, UP, {0x8C, 0, 0, 0});
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_is_pressed_reads_the_pressure() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = keycap("5bed83affb0c5dae", {0xFF, 0xFF});
    line.plug(fake);
    JacdacKeycapButton button;
    TEST_ASSERT_TRUE(button.isPressed());
    fake.reg(0x101, {0, 0});
    delay(60);  // past the reply kept by get
    TEST_ASSERT_FALSE(button.isPressed());
}

static void test_was_pressed_once_per_press() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = keycap();
    line.plug(fake);
    JacdacKeycapButton button;
    TEST_ASSERT_FALSE(button.wasPressed());  // binds and listens
    line.emit(fake, 1, DOWN);                // the module repeats the event: counted once
    TEST_ASSERT_TRUE(button.wasPressed());
    TEST_ASSERT_FALSE(button.wasPressed());
    TEST_ASSERT_EQUAL_INT(1, button.getPresses());
    TEST_ASSERT_EQUAL_INT(0, button.getPresses());
}

static void test_press_while_sleeping_is_kept() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = keycap();
    line.plug(fake);
    JacdacKeycapButton button;
    button.isConnected();
    press(line, fake);
    Jacdac.pollFromIsr();  // the DMA interrupt, while the program sleeps
    delay(2000);
    Jacdac.pollFromIsr();
    TEST_ASSERT_TRUE(button.wasPressed());
    TEST_ASSERT_TRUE(button.wasReleased());
    TEST_ASSERT_FALSE(button.wasReleased());
}

static void test_press_during_a_long_delay_is_kept() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = keycap();
    line.plug(fake);
    JacdacKeycapButton button;
    button.isConnected();
    press(line, fake);
    delay(5000);  // nothing polls: the bytes wait, among ten announces
    TEST_ASSERT_TRUE(button.wasPressed());
    TEST_ASSERT_FALSE(button.wasPressed());
    TEST_ASSERT_EQUAL_INT(1, button.getPresses());  // the repeats counted once
    TEST_ASSERT_TRUE(button.isConnected());
}

static void test_interrupt_inside_was_pressed_is_kept_out() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = keycap();
    line.plug(fake);
    JacdacKeycapButton button;
    button.isConnected();
    press(line, fake);
    bool inHook = false;
    int nested = 0;
    line.onRead = [&] {
        if (!inHook) {
            inHook = true;
            int before = line.reads;
            Jacdac.pollFromIsr();  // an interrupt in the middle of the method
            nested += line.reads - before;
            inHook = false;
        }
    };
    TEST_ASSERT_TRUE(button.wasPressed());
    line.onRead = nullptr;
    TEST_ASSERT_EQUAL_INT(0, nested);
    TEST_ASSERT_EQUAL_INT(0, button.getPresses() - 1);
}

static void test_hold_is_not_a_press() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = keycap();
    line.plug(fake);
    JacdacKeycapButton button;
    button.isConnected();
    line.emit(fake, 1, DOWN);
    line.emit(fake, 1, HOLD, {0xF4, 0x01, 0, 0});
    line.emit(fake, 1, HOLD, {0xE8, 0x03, 0, 0});
    TEST_ASSERT_EQUAL_INT(1, button.getPresses());
}

static void test_presses_stop_at_255() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = keycap();
    line.plug(fake);
    JacdacKeycapButton button;
    button.isConnected();
    for (int k = 0; k < 300; k++) {
        line.emit(fake, 1, DOWN, {}, 1);
        Jacdac.poll();
    }
    TEST_ASSERT_EQUAL_INT(255, button.getPresses());
}

static void test_missing_button() {
    FakeJacdacLine line;
    jacdacFresh(line);
    JacdacKeycapButton button;
    TEST_ASSERT_FALSE(button.isPressed());
    TEST_ASSERT_FALSE(button.wasPressed());
    TEST_ASSERT_FALSE(button.wasReleased());
    TEST_ASSERT_EQUAL_INT(0, button.getPresses());
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Keycap button: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

static void test_presses_follow_the_bound_button() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice aa = keycap("aa00000000000001");
    FakeJacdacDevice bb = keycap("bb00000000000002");
    line.plug(aa);
    line.plug(bb);
    JacdacKeycapButton zero(0);
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", zero.deviceId().c_str());
    line.unplug(aa);
    delay(2001);
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", zero.deviceId().c_str());
    line.plug(aa);
    press(line, aa);
    TEST_ASSERT_EQUAL_INT(0, zero.getPresses());
    press(line, bb);
    TEST_ASSERT_EQUAL_INT(1, zero.getPresses());
}

static void test_restart_keeps_listening() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = keycap();
    fake.restarts = 5;
    line.plug(fake);
    JacdacKeycapButton button;
    button.isConnected();
    line.emit(fake, 1, DOWN);
    TEST_ASSERT_EQUAL_INT(1, button.getPresses());
    delay(500);         // a restart takes longer than the copies of the last event
    fake.restarts = 1;  // the module restarted: its event counter starts again
    fake.counter = 0;
    line.announceAll();
    button.isConnected();
    line.emit(fake, 1, DOWN);  // same counter value as the press before the restart
    TEST_ASSERT_EQUAL_INT(1, button.getPresses());
}

static void test_rotary_button_is_not_a_keycap() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice rotary("f09666b4eb3f157c", {ROTARY, BUTTON});
    line.plug(rotary);
    TEST_ASSERT_FALSE(JacdacKeycapButton().isConnected());
    TEST_ASSERT_NOT_EQUAL(std::string::npos, jacdacLogged().find("(J01)"));
}

// Heard before the announce of its restart: the late copy comes after the new configuration.
static void test_late_copy_after_a_restart_counts_once() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = keycap();
    fake.restarts = 5;
    line.plug(fake);
    JacdacKeycapButton button;
    button.isConnected();
    delay(500);
    fake.restarts = 1;
    fake.counter = 0;
    const Bytes event = fake.event(1, DOWN);
    line.inject(event);
    TEST_ASSERT_TRUE(button.wasPressed());
    delay(60);
    line.announceAll();
    button.isConnected();  // configured again
    line.inject(event);
    TEST_ASSERT_FALSE(button.wasPressed());
}

// Two objects of the same number share the module: each one hears each press.
static void test_two_objects_of_the_same_number_both_hear() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = keycap();
    line.plug(fake);
    JacdacKeycapButton first;
    JacdacKeycapButton second;
    TEST_ASSERT_TRUE(first.isConnected());
    TEST_ASSERT_TRUE(second.isConnected());
    press(line, fake);
    TEST_ASSERT_TRUE(first.wasPressed());
    TEST_ASSERT_TRUE(second.wasPressed());
    TEST_ASSERT_TRUE(first.wasReleased());
    TEST_ASSERT_TRUE(second.wasReleased());
    TEST_ASSERT_EQUAL_INT(1, first.getPresses());
    TEST_ASSERT_EQUAL_INT(1, second.getPresses());
}

// An object local to a function, of the same number as a global one ("read the button in a
// helper"): once destroyed, the global one still hears.
static void test_a_local_object_destroyed_leaves_the_first_one_hearing() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = keycap();
    line.plug(fake);
    JacdacKeycapButton button;
    TEST_ASSERT_TRUE(button.isConnected());
    {
        JacdacKeycapButton local;
        TEST_ASSERT_TRUE(local.isConnected());
    }
    press(line, fake);
    TEST_ASSERT_TRUE(button.wasPressed());
    TEST_ASSERT_EQUAL_INT(1, button.getPresses());
    TEST_ASSERT_EQUAL_UINT(1, Jacdac.subscriptionCount());
}

// The module stays held by the objects left: no other number, no choose() takes it.
static void test_a_shared_module_stays_held_until_its_last_object_goes() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = keycap();
    line.plug(fake);
    {
        JacdacKeycapButton button;
        TEST_ASSERT_TRUE(button.isConnected());
        {
            JacdacKeycapButton local;
            TEST_ASSERT_TRUE(local.isConnected());
        }
        TEST_ASSERT_TRUE(Jacdac.held(fake.id.data()));
        JacdacKeycapButton other(1);
        TEST_ASSERT_FALSE(other.isConnected());
        JacdacKeycapButton chosen;
        press(line, fake);
        TEST_ASSERT_FALSE(chosen.choose("Appuie", 1000));
        TEST_ASSERT_TRUE(button.wasPressed());
    }
    TEST_ASSERT_FALSE(Jacdac.held(fake.id.data()));
    TEST_ASSERT_EQUAL_UINT(0, Jacdac.subscriptionCount());
}

// A service is heard by 4 objects at most: a fifth one gets the place of the first one destroyed.
static void test_a_fifth_object_hears_once_a_place_is_free() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = keycap();
    line.plug(fake);
    JacdacKeycapButton second;
    JacdacKeycapButton third;
    JacdacKeycapButton fourth;
    JacdacKeycapButton fifth;
    {
        JacdacKeycapButton first;
        TEST_ASSERT_TRUE(first.isConnected());
        TEST_ASSERT_TRUE(second.isConnected());
        TEST_ASSERT_TRUE(third.isConnected());
        TEST_ASSERT_TRUE(fourth.isConnected());
        TEST_ASSERT_TRUE(fifth.isConnected());
        press(line, fake);
        TEST_ASSERT_TRUE(first.wasPressed());
        TEST_ASSERT_TRUE(second.wasPressed());
        TEST_ASSERT_TRUE(third.wasPressed());
        TEST_ASSERT_TRUE(fourth.wasPressed());
        TEST_ASSERT_FALSE(fifth.wasPressed());
    }
    TEST_ASSERT_FALSE(fifth.wasPressed());  // a call of its own takes the place left
    press(line, fake);
    TEST_ASSERT_TRUE(fifth.wasPressed());
    TEST_ASSERT_TRUE(second.wasPressed());
}

// Two objects of one number move together: the one not called while its module was away follows
// the other one, even once the module is back.
static void test_an_object_follows_the_module_its_number_moved_to() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice x = keycap("aa00000000000001");
    FakeJacdacDevice y = keycap("bb00000000000002");
    line.plug(x);
    line.plug(y);
    JacdacKeycapButton a;
    JacdacKeycapButton b;
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", a.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("aa00000000000001", b.deviceId().c_str());
    line.unplug(x);
    delay(2001);
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", a.deviceId().c_str());
    line.plug(x);
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", b.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("bb00000000000002", a.deviceId().c_str());
    TEST_ASSERT_FALSE(Jacdac.held(x.id.data()));
}

// Issue #766: a press nobody read went to the button plugged in place of the one pressed.
static void test_presses_of_a_button_unplugged_do_not_pass_to_the_next_one() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice aa = keycap("aa00000000000001");
    FakeJacdacDevice bb = keycap("bb00000000000002");
    line.plug(aa);
    JacdacKeycapButton button;
    TEST_ASSERT_TRUE(button.isConnected());
    press(line, aa);
    line.unplug(aa);
    delay(2001);
    line.plug(bb);
    TEST_ASSERT_EQUAL_INT(0, button.getPresses());
    TEST_ASSERT_FALSE(button.wasPressed());
    TEST_ASSERT_FALSE(button.wasReleased());
    press(line, bb);
    TEST_ASSERT_EQUAL_INT(1, button.getPresses());
}

// The same when the sketch looked at the bus meanwhile, and the same button comes back.
static void test_presses_are_kept_for_a_button_plugged_back() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice aa = keycap("aa00000000000001");
    FakeJacdacDevice bb = keycap("bb00000000000002");
    line.plug(aa);
    JacdacKeycapButton button;
    TEST_ASSERT_TRUE(button.isConnected());
    press(line, aa);
    line.unplug(aa);
    delay(2001);
    TEST_ASSERT_FALSE(button.isConnected());
    line.plug(aa);
    TEST_ASSERT_TRUE(button.isConnected());
    TEST_ASSERT_EQUAL_INT(1, button.getPresses());
    press(line, aa);
    line.unplug(aa);
    delay(2001);
    TEST_ASSERT_FALSE(button.isConnected());
    line.plug(bb);
    TEST_ASSERT_EQUAL_INT(0, button.getPresses());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_is_pressed_reads_the_pressure);
    RUN_TEST(test_was_pressed_once_per_press);
    RUN_TEST(test_press_while_sleeping_is_kept);
    RUN_TEST(test_press_during_a_long_delay_is_kept);
    RUN_TEST(test_interrupt_inside_was_pressed_is_kept_out);
    RUN_TEST(test_hold_is_not_a_press);
    RUN_TEST(test_presses_stop_at_255);
    RUN_TEST(test_missing_button);
    RUN_TEST(test_presses_follow_the_bound_button);
    RUN_TEST(test_restart_keeps_listening);
    RUN_TEST(test_rotary_button_is_not_a_keycap);
    RUN_TEST(test_late_copy_after_a_restart_counts_once);
    RUN_TEST(test_two_objects_of_the_same_number_both_hear);
    RUN_TEST(test_a_local_object_destroyed_leaves_the_first_one_hearing);
    RUN_TEST(test_a_shared_module_stays_held_until_its_last_object_goes);
    RUN_TEST(test_a_fifth_object_hears_once_a_place_is_free);
    RUN_TEST(test_an_object_follows_the_module_its_number_moved_to);
    RUN_TEST(test_presses_of_a_button_unplugged_do_not_pass_to_the_next_one);
    RUN_TEST(test_presses_are_kept_for_a_button_plugged_back);
    return UNITY_END();
}
