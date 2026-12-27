// SPDX-License-Identifier: GPL-3.0-or-later
// choose(), ported from test_jacdac_choose_mock.py (micropython-steami-lib). In C++ it is a
// method of a global object: left.choose("...") instead of left = KeycapButton.choose("...").

#include <unity.h>

#include <functional>
#include <utility>
#include <vector>

#include "JacdacButtons.h"
#include "JacdacSlider.h"
#include "jacdac_test_bus.h"

constexpr uint32_t BUTTON = 0x1473A263;
constexpr uint32_t ROTARY = 0x10FA29C9;
constexpr uint32_t POTENTIOMETER = 0x1F274746;
constexpr uint8_t DOWN = 0x01;
constexpr uint8_t UP = 0x02;
constexpr const char* A = "aa00000000000001";
constexpr const char* B = "bb00000000000002";

/// Gestures made at given times while the program waits.
class Gestures {
   public:
    explicit Gestures(FakeJacdacLine& line) : _line(line) {
        clockHook() = [this] {
            for (auto& due : _due) {
                if (due.second && millis() >= due.first) {
                    std::function<void()> action = due.second;
                    due.second = nullptr;
                    action();
                }
            }
            _line.tick();
        };
    }
    ~Gestures() {
        FakeJacdacLine* line = &_line;
        clockHook() = [line] { line->tick(); };
    }

    /// Runs `action` once the clock reaches `ms` after now.
    void at(uint32_t ms, std::function<void()> action) {
        _due.emplace_back(millis() + ms, std::move(action));
    }

   private:
    FakeJacdacLine& _line;
    std::vector<std::pair<uint32_t, std::function<void()>>> _due;
};

static FakeJacdacDevice keycap(const char* id) {
    FakeJacdacDevice d(id, {BUTTON});
    d.reg(0x101, {0, 0});
    return d;
}

static FakeJacdacDevice rotary(const char* id) {
    FakeJacdacDevice d(id, {ROTARY, BUTTON});
    d.reg(0x101, fakeJacdacU32(0), 1);
    d.reg(0x101, {0, 0}, 2);
    return d;
}

static std::function<void()> press(FakeJacdacLine& line, FakeJacdacDevice& d, uint8_t index = 1) {
    return [&line, &d, index] {
        line.emit(d, index, DOWN);
        line.emit(d, index, UP, {0x8C, 0, 0, 0});
    };
}

static int count(const std::string& text, const char* what) {
    int n = 0;
    for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) {
        n++;
    }
    return n;
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_choose_prints_the_text_and_waits_for_a_press() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice aa = keycap(A);
    FakeJacdacDevice bb = keycap(B);
    line.plug(aa);
    line.plug(bb);
    g.at(1000, press(line, bb));
    JacdacKeycapButton left;
    TEST_ASSERT_TRUE(left.choose("Appuie sur le bouton gauche"));
    TEST_ASSERT_EQUAL_STRING(B, left.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING("Appuie sur le bouton gauche\n", jacdacLogged().c_str());
}

static void test_choose_waits_even_with_one_module() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice aa = keycap(A);
    line.plug(aa);
    uint32_t start = millis();
    JacdacKeycapButton button;
    TEST_ASSERT_FALSE(button.choose("Appuie", 3000));
    TEST_ASSERT_TRUE(millis() - start >= 3000);
    TEST_ASSERT_FALSE(button.isConnected());
}

// Modules that hear no client announce for 2 s act as if no brain were connected. A button is
// only listened to while choose() waits, so nothing else would send a frame.
static void test_choose_keeps_the_client_announce_going() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice aa = keycap(A);
    line.plug(aa);
    const size_t before = line.clientAnnounces().size();
    JacdacKeycapButton button;
    TEST_ASSERT_FALSE(button.choose("Appuie", 3000));
    // One every 500 ms.
    TEST_ASSERT_INT_WITHIN(1, 6, static_cast<int>(line.clientAnnounces().size() - before));
}

static void test_second_choose_skips_the_taken_button() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice aa = keycap(A);
    FakeJacdacDevice bb = keycap(B);
    line.plug(aa);
    line.plug(bb);
    g.at(500, press(line, aa));
    JacdacKeycapButton left;
    left.choose("gauche");
    g.at(500, press(line, aa));
    g.at(1500, press(line, bb));
    JacdacKeycapButton right;
    right.choose("droite");
    TEST_ASSERT_EQUAL_STRING(A, left.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING(B, right.deviceId().c_str());
}

// Two rounds of choose() on objects local to a function ("restart the game"): the objects of
// the first round are destroyed, so their modules are free again for the second.
static bool chooseRound(Gestures& g, FakeJacdacLine& line, FakeJacdacDevice& aa,
                        FakeJacdacDevice& bb) {
    JacdacKeycapButton left;
    JacdacKeycapButton right;
    g.at(500, press(line, aa));
    const bool leftChosen = left.choose("gauche", 5000);
    g.at(500, press(line, bb));
    const bool rightChosen = right.choose("droite", 5000);
    return leftChosen && rightChosen;
}

static void test_destroyed_objects_free_their_modules_for_choose() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice aa = keycap(A);
    FakeJacdacDevice bb = keycap(B);
    line.plug(aa);
    line.plug(bb);
    TEST_ASSERT_TRUE(chooseRound(g, line, aa, bb));
    TEST_ASSERT_TRUE(chooseRound(g, line, aa, bb));
}

static void test_late_repeat_of_the_choosing_press() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice aa = keycap(A);
    line.plug(aa);
    Bytes down = aa.event(1, DOWN);
    g.at(500, [&] { line.inject(down); });
    JacdacKeycapButton button;
    button.choose("gauche");
    line.inject(down);  // a repeat of the choosing press, after choose() returned
    TEST_ASSERT_EQUAL_INT(0, button.getPresses());
    press(line, aa)();
    TEST_ASSERT_EQUAL_INT(1, button.getPresses());
}

// The up event of the choosing press comes after choose() returned, with a new counter.
static void test_release_of_the_choosing_press_is_not_counted() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice aa = keycap(A);
    line.plug(aa);
    g.at(500, [&] { line.emit(aa, 1, DOWN); });
    JacdacKeycapButton button;
    button.choose("gauche");
    TEST_ASSERT_FALSE(button.wasPressed());
    TEST_ASSERT_EQUAL_INT(0, button.getPresses());
    line.emit(aa, 1, UP);
    TEST_ASSERT_FALSE(button.wasReleased());
    press(line, aa)();
    TEST_ASSERT_TRUE(button.wasReleased());
}

static void test_release_counts_when_the_choosing_one_was_lost() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice aa = keycap(A);
    line.plug(aa);
    g.at(500, [&] { line.emit(aa, 1, DOWN); });
    JacdacKeycapButton button;
    button.choose("gauche");
    press(line, aa)();  // the next press: its release is counted
    TEST_ASSERT_TRUE(button.wasReleased());
}

static void test_choose_reminds_every_5s() {
    FakeJacdacLine line;
    jacdacFresh(line);
    JacdacKeycapButton button;
    button.choose("Appuie", 12000);
    TEST_ASSERT_EQUAL_INT(
        2, count(jacdacLogged(), "[STeaMi] Keycap button: no free one on the Jacdac bus (J04)\n"));
}

static void test_timed_out_object_stays_missing() {
    FakeJacdacLine line;
    jacdacFresh(line);
    JacdacKeycapButton button;
    button.choose("Appuie", 1000);
    FakeJacdacDevice aa = keycap(A);
    line.plug(aa);
    for (int k = 0; k < 3; k++) {
        TEST_ASSERT_FALSE(button.isConnected());
    }
    TEST_ASSERT_EQUAL_INT(1, count(jacdacLogged(), "(J01)"));
}

static void test_choose_again_after_a_timeout_binds() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    JacdacKeycapButton button;
    button.choose("Appuie", 1000);
    FakeJacdacDevice aa = keycap(A);
    line.plug(aa);
    g.at(500, press(line, aa));
    TEST_ASSERT_TRUE(button.choose("Appuie"));
    TEST_ASSERT_EQUAL_STRING(A, button.deviceId().c_str());
}

static void test_choose_slider_by_moving_it() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice still(A, {POTENTIOMETER});
    still.reg(0x101, {0x00, 0x80});
    FakeJacdacDevice moved(B, {POTENTIOMETER});
    moved.reg(0x101, {0x00, 0x80});
    line.plug(still);
    line.plug(moved);
    g.at(500, [&] { still.reg(0x101, {0x00, 0x81}); });   // 0.4 point: not a move
    g.at(1000, [&] { moved.reg(0x101, {0x00, 0xA0}); });  // 12.5 points
    JacdacSlider slider;
    slider.choose("Bouge le curseur");
    TEST_ASSERT_EQUAL_STRING(B, slider.deviceId().c_str());
}

static void test_choose_rotary_by_turning_it() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice one = rotary(A);
    FakeJacdacDevice two = rotary(B);
    line.plug(one);
    line.plug(two);
    g.at(800, [&] { two.reg(0x101, fakeJacdacU32(static_cast<uint32_t>(-1)), 1); });
    JacdacRotaryButton knob;
    knob.choose("Tourne");
    TEST_ASSERT_EQUAL_STRING(B, knob.deviceId().c_str());
}

// A module that restarts while choose() waits counts its clicks from 0 again: that is no turn.
static void test_rotary_that_restarts_is_not_taken_for_a_turn() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice one = rotary(A);
    one.restarts = 5;
    one.reg(0x101, fakeJacdacU32(7), 1);
    line.plug(one);
    g.at(800, [&] {
        one.restarts = 1;
        one.reg(0x101, fakeJacdacU32(0), 1);
        line.announceAll();
    });
    JacdacRotaryButton knob;
    TEST_ASSERT_FALSE(knob.choose("Tourne", 2000));
}

// Its readings are taken again after the restart: a turn made afterwards still chooses it.
static void test_rotary_turned_after_a_restart_is_chosen() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice one = rotary(A);
    one.restarts = 5;
    one.reg(0x101, fakeJacdacU32(7), 1);
    line.plug(one);
    g.at(800, [&] {
        one.restarts = 1;
        one.reg(0x101, fakeJacdacU32(0), 1);
        line.announceAll();
    });
    g.at(1600, [&] { one.reg(0x101, fakeJacdacU32(1), 1); });
    JacdacRotaryButton knob;
    TEST_ASSERT_TRUE(knob.choose("Tourne", 3000));
    TEST_ASSERT_EQUAL_STRING(A, knob.deviceId().c_str());
    TEST_ASSERT_TRUE(millis() >= 1000 + 1600);
}

/// A rotary button that restarts just as it is asked its position: the announce of the restart
/// and the position counted from 0 again come in the same read.
struct RestartingRotary : FakeJacdacDevice {
    bool armed = false;

    using FakeJacdacDevice::FakeJacdacDevice;

    std::vector<Bytes> handle(const Bytes& data) override {
        const bool reading = data[13] == 1 && data[14] == 0x01 && data[15] == 0x11;
        if (!armed || !reading) {
            return FakeJacdacDevice::handle(data);
        }
        armed = false;
        restarts = 1;
        reg(0x101, fakeJacdacU32(0), 1);
        std::vector<Bytes> out = {announce()};
        for (Bytes& answer : FakeJacdacDevice::handle(data)) {
            out.push_back(answer);
        }
        return out;
    }
};

static void test_rotary_that_restarts_while_asked_is_not_taken_for_a_turn() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    RestartingRotary one(A, {ROTARY, BUTTON});
    one.restarts = 5;
    one.reg(0x101, fakeJacdacU32(7), 1);
    one.reg(0x101, {0, 0}, 2);
    line.plug(one);
    g.at(800, [&] { one.armed = true; });
    JacdacRotaryButton knob;
    TEST_ASSERT_FALSE(knob.choose("Tourne", 2000));
    TEST_ASSERT_FALSE(one.armed);
}

static void test_choose_rotary_by_pressing_it() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice one = rotary(A);
    line.plug(one);
    g.at(800, press(line, one, 2));
    JacdacRotaryButton knob;
    knob.choose("Appuie");
    TEST_ASSERT_EQUAL_STRING(A, knob.deviceId().c_str());
}

static void test_keycap_choose_ignores_a_rotary_button() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice knob = rotary(B);
    FakeJacdacDevice aa = keycap(A);
    line.plug(knob);
    line.plug(aa);
    g.at(500, press(line, knob, 2));
    g.at(1000, press(line, aa));
    JacdacKeycapButton button;
    button.choose("Appuie");
    TEST_ASSERT_EQUAL_STRING(A, button.deviceId().c_str());
}

static void test_chosen_object_survives_a_restart() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice aa = keycap(A);
    aa.restarts = 5;
    line.plug(aa);
    g.at(500, press(line, aa));
    JacdacKeycapButton button;
    button.choose("Appuie");
    aa.restarts = 1;
    aa.counter = 0;
    line.announceAll();
    TEST_ASSERT_EQUAL_STRING(A, button.deviceId().c_str());
    press(line, aa)();
    TEST_ASSERT_EQUAL_INT(1, button.getPresses());
}

static void test_temporary_listeners_are_removed() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice aa = keycap(A);
    FakeJacdacDevice bb = keycap(B);
    line.plug(aa);
    line.plug(bb);
    g.at(500, press(line, aa));
    JacdacKeycapButton button;
    button.choose("Appuie");
    TEST_ASSERT_EQUAL_UINT(1, Jacdac.subscriptionCount());  // the chosen object's own
}

static void test_replugged_chosen_button_is_not_chosen_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice aa = keycap(A);
    FakeJacdacDevice bb = keycap(B);
    line.plug(aa);
    line.plug(bb);
    g.at(500, press(line, aa));
    JacdacKeycapButton left;
    left.choose("gauche");
    line.unplug(aa);
    delay(2500);
    Jacdac.poll();
    line.plug(aa);
    g.at(500, press(line, aa));
    g.at(1500, press(line, bb));
    JacdacKeycapButton right;
    right.choose("droite");
    TEST_ASSERT_EQUAL_STRING(A, left.deviceId().c_str());
    TEST_ASSERT_EQUAL_STRING(B, right.deviceId().c_str());
    press(line, aa)();
    press(line, bb)();
    // left also heard the press on A made during the second choose(): A is its button.
    TEST_ASSERT_EQUAL_INT(2, left.getPresses());
    TEST_ASSERT_EQUAL_INT(1, right.getPresses());
}

// The object keeps its unplugged module for itself; chosen again, it gives it back first.
static void test_choose_again_without_the_module_frees_it() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice aa = keycap(A);
    line.plug(aa);
    g.at(500, press(line, aa));
    JacdacKeycapButton button;
    TEST_ASSERT_TRUE(button.choose("Appuie"));
    line.unplug(aa);
    delay(2500);
    TEST_ASSERT_FALSE(button.isConnected());
    line.plug(aa);
    g.at(500, press(line, aa));
    TEST_ASSERT_TRUE(button.choose("Appuie encore", 3000));
    TEST_ASSERT_EQUAL_STRING(A, button.deviceId().c_str());
}

// Pressed, then gone before the object binds: nothing may stay held for it.
static void test_a_module_gone_right_after_its_choice_is_not_held() {
    FakeJacdacLine line;
    jacdacFresh(line);
    Gestures g(line);
    FakeJacdacDevice aa = keycap(A);
    line.plug(aa);
    bool heard = false;
    g.at(500, [&] {
        press(line, aa)();
        line.unplug(aa);
        // 3 s go by between the read that hears the press and the next one.
        line.onRead = [&] {
            if (!line.rx.empty()) {
                heard = true;
            } else if (heard) {
                millisClock() += 3000;
                heard = false;
            }
        };
    });
    JacdacKeycapButton button;
    button.choose("Appuie", 5000);
    line.onRead = nullptr;
    TEST_ASSERT_EQUAL_UINT(0, Jacdac.deviceCount());  // gone before the object bound
    TEST_ASSERT_FALSE(Jacdac.held(aa.id.data()));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_choose_prints_the_text_and_waits_for_a_press);
    RUN_TEST(test_choose_waits_even_with_one_module);
    RUN_TEST(test_choose_keeps_the_client_announce_going);
    RUN_TEST(test_second_choose_skips_the_taken_button);
    RUN_TEST(test_destroyed_objects_free_their_modules_for_choose);
    RUN_TEST(test_late_repeat_of_the_choosing_press);
    RUN_TEST(test_release_of_the_choosing_press_is_not_counted);
    RUN_TEST(test_release_counts_when_the_choosing_one_was_lost);
    RUN_TEST(test_choose_reminds_every_5s);
    RUN_TEST(test_timed_out_object_stays_missing);
    RUN_TEST(test_choose_again_after_a_timeout_binds);
    RUN_TEST(test_choose_slider_by_moving_it);
    RUN_TEST(test_choose_rotary_by_turning_it);
    RUN_TEST(test_rotary_that_restarts_is_not_taken_for_a_turn);
    RUN_TEST(test_rotary_turned_after_a_restart_is_chosen);
    RUN_TEST(test_rotary_that_restarts_while_asked_is_not_taken_for_a_turn);
    RUN_TEST(test_choose_rotary_by_pressing_it);
    RUN_TEST(test_keycap_choose_ignores_a_rotary_button);
    RUN_TEST(test_chosen_object_survives_a_restart);
    RUN_TEST(test_temporary_listeners_are_removed);
    RUN_TEST(test_replugged_chosen_button_is_not_chosen_again);
    RUN_TEST(test_choose_again_without_the_module_frees_it);
    RUN_TEST(test_a_module_gone_right_after_its_choice_is_not_held);
    return UNITY_END();
}
