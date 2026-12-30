// SPDX-License-Identifier: GPL-3.0-or-later
// RGB Strip, ported from test_jacdac_rgbstrip_mock.py (micropython-steami-lib).

#include <math.h>
#include <unity.h>

#include "JacdacRgbStrip.h"
#include "jacdac_test_bus.h"

using Packet = std::tuple<uint8_t, uint16_t, Bytes>;  // service index, register, payload

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

#include "JacdacRgbRing.h"

constexpr uint32_t STRIP = 0x126F00E0;

struct Bench {
    FakeJacdacLine line;
    FakeJacdacDevice fake{"28a27704d2c2c5e9", {STRIP}};
    FakeJacdacDevice power{"118bb46cb0c1ab67", {0x1FA4C95A}};
    explicit Bench(uint8_t pixels = 3) {
        fake.reg(0x81, {pixels, 0});
        jacdacFresh(line);
        line.plug(power);
        line.plug(fake);
    }
    bool wrote(uint16_t reg, const Bytes& value) const {
        for (const Packet& w : fake.writes) {
            if (w == Packet(1, reg, value)) {
                return true;
            }
        }
        return false;
    }
};

/// The light program that shows one colour per pixel.
static Packet program(const Bytes& colours) {
    Bytes p = {0xD0, 0xC0, static_cast<uint8_t>(colours.size() / 3)};
    p.insert(p.end(), colours.begin(), colours.end());
    p.push_back(0xD5);
    p.push_back(0x00);
    return Packet(1, 0x81, p);
}

static void test_binding_writes_safe_defaults() {
    Bench bench;
    TEST_ASSERT_EQUAL_INT(3, JacdacRgbStrip().numPixels());
    TEST_ASSERT_TRUE(bench.wrote(0x01, {26}));     // about 10 %
    TEST_ASSERT_TRUE(bench.wrote(0x07, {60, 0}));  // 60 mA
    TEST_ASSERT_FALSE(bench.wrote(0x81, {3, 0}));  // the length is left alone
}

static void test_fill_and_clear() {
    Bench bench;
    JacdacRgbStrip strip;
    strip.fill(1, 2, 300);
    TEST_ASSERT_TRUE(bench.fake.commands.back() == program({1, 2, 255, 1, 2, 255, 1, 2, 255}));
    strip.clear();
    TEST_ASSERT_TRUE(bench.fake.commands.back() == program(Bytes(9, 0)));
}

static void test_pixels_wait_for_show() {
    Bench bench;
    JacdacRgbStrip strip;
    strip.setPixel(1, 10, 20, 30);
    strip.setPixel(3, 9, 9, 9);  // past the end
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.commands.size());
    strip.show();
    TEST_ASSERT_TRUE(bench.fake.commands.back() == program({0, 0, 0, 10, 20, 30, 0, 0, 0}));
}

static void test_a_long_strip_fits_in_one_frame() {
    Bench bench(200);
    JacdacRgbStrip strip;
    TEST_ASSERT_EQUAL_INT(75, strip.numPixels());
    strip.fill(1, 2, 3);
    TEST_ASSERT_EQUAL_UINT32(3 + 225 + 2, std::get<2>(bench.fake.commands.back()).size());
    TEST_ASSERT_EQUAL_HEX8(0x00, std::get<2>(bench.fake.commands.back()).back());
}

static void test_the_length_can_be_set() {
    Bench bench(32);
    JacdacRgbStrip strip(0, 10);
    TEST_ASSERT_EQUAL_INT(10, strip.numPixels());
    TEST_ASSERT_TRUE(bench.wrote(0x81, {10, 0}));
}

static void test_the_same_length_is_not_written() {
    Bench bench(10);
    TEST_ASSERT_EQUAL_INT(10, JacdacRgbStrip(0, 10).numPixels());
    TEST_ASSERT_FALSE(bench.wrote(0x81, {10, 0}));
}

static void test_the_length_is_limited() {
    Bench bench(32);
    TEST_ASSERT_EQUAL_INT(75, JacdacRgbStrip(0, 500).numPixels());
    TEST_ASSERT_TRUE(bench.wrote(0x81, {75, 0}));
}

static void test_the_current_is_shared_with_the_rings() {
    Bench bench;
    FakeJacdacDevice ring("943aa9036cc36b98", {0x1609D4F0});
    ring.reg(0x182, {8, 0});
    bench.line.plug(ring);
    JacdacRgbRing first;
    first.numPixels();
    JacdacRgbStrip strip;
    strip.numPixels();
    TEST_ASSERT_TRUE(bench.wrote(0x07, {30, 0}));
    TEST_ASSERT_TRUE(ring.registers[std::make_pair(uint8_t(1), uint16_t(0x07))] == (Bytes{30, 0}));
}

// The budget is shared between the modules: a second object of the ring takes nothing more.
static void test_two_objects_of_the_ring_and_a_strip_get_half_each() {
    Bench bench;
    FakeJacdacDevice ring("943aa9036cc36b98", {0x1609D4F0});
    ring.reg(0x182, {8, 0});
    bench.line.plug(ring);
    JacdacRgbRing first;
    JacdacRgbRing second;
    JacdacRgbStrip strip;
    first.numPixels();
    second.numPixels();
    strip.numPixels();
    first.clear();
    second.clear();
    strip.clear();
    TEST_ASSERT_FALSE(bench.wrote(0x07, {20, 0}));
    TEST_ASSERT_TRUE(bench.fake.registers[std::make_pair(uint8_t(1), uint16_t(0x07))] ==
                     (Bytes{30, 0}));
    TEST_ASSERT_TRUE(ring.registers[std::make_pair(uint8_t(1), uint16_t(0x07))] == (Bytes{30, 0}));
}

/// A strip that loses the first frames of light programs, or their acknowledgements.
struct LossyStrip : FakeJacdacDevice {
    using FakeJacdacDevice::FakeJacdacDevice;
    int programs = 0;  // frames of light programs sent to it
    int lostFrames = 0;
    int lostAcks = 0;
    std::vector<Bytes> handle(const Bytes& data) override {
        const bool program = Bytes(data.begin() + 4, data.begin() + 12) == id && data[13] == 1 &&
                             data[14] == 0x81 && data[15] == 0;
        if (!program) {
            return FakeJacdacDevice::handle(data);
        }
        programs++;
        if (lostFrames > 0) {
            lostFrames--;
            return {};
        }
        std::vector<Bytes> out = FakeJacdacDevice::handle(data);
        if (lostAcks > 0) {
            lostAcks--;
            out.clear();
        }
        return out;
    }
};

static void test_a_lost_clear_is_sent_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    LossyStrip fake("28a27704d2c2c5e9", {STRIP});
    fake.reg(0x81, {3, 0});
    line.plug(fake);
    JacdacRgbStrip strip;
    strip.fill(1, 2, 3);
    TEST_ASSERT_EQUAL_INT(1, fake.programs);  // acknowledged: sent once
    fake.lostFrames = 1;
    strip.clear();
    TEST_ASSERT_EQUAL_INT(3, fake.programs);
    TEST_ASSERT_TRUE(Packet(1, 0x81, std::get<2>(fake.commands.back())) == program(Bytes(9, 0)));
}

static void test_a_lost_acknowledgement_sends_the_frame_twice() {
    FakeJacdacLine line;
    jacdacFresh(line);
    LossyStrip fake("28a27704d2c2c5e9", {STRIP});
    fake.reg(0x81, {3, 0});
    line.plug(fake);
    JacdacRgbStrip strip;
    strip.numPixels();
    fake.lostAcks = 1;
    strip.fill(1, 2, 3);
    TEST_ASSERT_EQUAL_INT(2, fake.programs);
    TEST_ASSERT_EQUAL_UINT32(2, fake.commands.size());
}

static void test_the_length_is_set_again_after_a_restart() {
    Bench bench(15);
    bench.fake.restarts = 5;
    bench.line.announceAll();
    JacdacRgbStrip strip(0, 30);
    strip.fill(1, 2, 3);
    strip.numPixels();
    bench.fake.restarts = 1;
    bench.fake.reg(0x81, {15, 0});
    bench.line.announceAll();
    strip.fill(1, 2, 3);
    TEST_ASSERT_TRUE(bench.fake.registers[std::make_pair(uint8_t(1), uint16_t(0x81))] ==
                     (Bytes{30, 0}));
    TEST_ASSERT_EQUAL_UINT32(3 + 90 + 2, std::get<2>(bench.fake.commands.back()).size());
}

static void test_brightness() {
    Bench bench;
    JacdacRgbStrip().setBrightness(50);
    TEST_ASSERT_TRUE(bench.wrote(0x01, {128}));
}

static void test_hint_without_a_power_module() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake("28a27704d2c2c5e9", {STRIP});
    fake.reg(0x81, {3, 0});
    line.plug(fake);
    JacdacRgbStrip().clear();
    TEST_ASSERT_EQUAL_STRING("[STeaMi] RGB strip: plug in the Jacdac Power module (J05)\n",
                             jacdacLogged().c_str());
}

static void test_missing_strip() {
    FakeJacdacLine line;
    jacdacFresh(line);
    JacdacRgbStrip strip;
    strip.fill(1, 2, 3);
    TEST_ASSERT_EQUAL_INT(0, strip.numPixels());
    TEST_ASSERT_EQUAL_STRING(
        "[STeaMi] RGB strip: not on the Jacdac bus, nor any module: "
        "check the charger of the Power module (J01)\n",
        jacdacLogged().c_str());
}

// -- what was shown comes back after a restart

/// A strip that tells in which order it got its registers ('r' and the register) and its light
/// programs ('p').
struct OrderedStrip : FakeJacdacDevice {
    using FakeJacdacDevice::FakeJacdacDevice;
    std::vector<std::pair<char, uint16_t>> order;
    std::vector<Bytes> handle(const Bytes& data) override {
        if (Bytes(data.begin() + 4, data.begin() + 12) == id && data[13] == 1) {
            const uint16_t command = static_cast<uint16_t>(data[14] | data[15] << 8);
            if ((command & 0xF000) == 0x2000) {
                order.emplace_back('r', command & 0x0FFF);
            } else if (command == 0x81) {
                order.emplace_back('p', 0);
            }
        }
        return FakeJacdacDevice::handle(data);
    }
};

struct OrderedBench {
    FakeJacdacLine line;
    OrderedStrip fake{"28a27704d2c2c5e9", {STRIP}};
    FakeJacdacDevice power{"118bb46cb0c1ab67", {0x1FA4C95A}};
    OrderedBench() {
        fake.reg(0x81, {3, 0});
        fake.restarts = 5;
        jacdacFresh(line);
        line.plug(power);
        line.plug(fake);
    }
    void restart() {
        fake.restarts = 5;  // a real restart each time: the counter climbs, then falls
        line.announceAll();
        fake.restarts = 1;
        fake.reg(0x81, {3, 0});
        fake.order.clear();
        fake.commands.clear();
        line.announceAll();
    }
};

static void test_a_restart_runs_the_image_again_after_the_cap() {
    OrderedBench bench;
    JacdacRgbStrip strip(0, 2);
    strip.fill(1, 2, 3);
    bench.restart();
    strip.numPixels();
    const std::vector<std::pair<char, uint16_t>> expected = {
        {'r', 0x81}, {'r', 0x01}, {'r', 0x07}, {'p', 0}};
    TEST_ASSERT_TRUE(bench.fake.order == expected);
    TEST_ASSERT_TRUE(bench.fake.commands.back() == program({1, 2, 3, 1, 2, 3}));
    strip.numPixels();  // once
    TEST_ASSERT_EQUAL_UINT32(1, bench.fake.commands.size());
}

static void test_a_restart_runs_what_was_shown_not_the_buffer() {
    OrderedBench bench;
    JacdacRgbStrip strip;
    strip.fill(1, 2, 3);
    strip.setPixel(0, 9, 9, 9);  // not shown yet
    bench.restart();
    strip.setPixel(1, 8, 8, 8);
    TEST_ASSERT_EQUAL_UINT32(1, bench.fake.commands.size());
    TEST_ASSERT_TRUE(bench.fake.commands[0] == program({1, 2, 3, 1, 2, 3, 1, 2, 3}));
    strip.show();
    TEST_ASSERT_TRUE(bench.fake.commands.back() == program({9, 9, 9, 8, 8, 8, 1, 2, 3}));
}

static void test_a_restart_runs_nothing_before_a_first_image() {
    OrderedBench bench;
    JacdacRgbStrip strip;
    strip.setPixel(0, 9, 9, 9);
    bench.restart();
    strip.numPixels();
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.commands.size());
    JacdacRgbStrip().fill(1, 2, 3);
    bench.restart();
    JacdacRgbStrip().numPixels();  // a new object knows no image
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.commands.size());
}

static void test_a_new_image_after_a_restart_is_run_alone() {
    OrderedBench bench;
    JacdacRgbStrip strip;
    strip.fill(1, 2, 3);
    bench.restart();
    strip.clear();
    TEST_ASSERT_EQUAL_UINT32(1, bench.fake.commands.size());  // not the old image first
    TEST_ASSERT_TRUE(bench.fake.commands[0] == program(Bytes(9, 0)));
}

static void test_an_image_lost_after_a_restart_is_run_again_at_the_next_call() {
    FakeJacdacLine line;
    jacdacFresh(line);
    LossyStrip fake("28a27704d2c2c5e9", {STRIP});
    fake.reg(0x81, {3, 0});
    fake.restarts = 5;
    line.plug(fake);
    JacdacRgbStrip strip;
    strip.fill(1, 2, 3);
    fake.restarts = 1;
    fake.commands.clear();
    line.announceAll();
    fake.lostFrames = 100;  // every attempt of this call
    strip.numPixels();
    TEST_ASSERT_EQUAL_UINT32(0, fake.commands.size());
    fake.lostFrames = 0;
    strip.numPixels();
    TEST_ASSERT_EQUAL_UINT32(1, fake.commands.size());
    TEST_ASSERT_TRUE(Packet(1, 0x81, std::get<2>(fake.commands[0])) ==
                     program({1, 2, 3, 1, 2, 3, 1, 2, 3}));
}

/// A strip that can lose the writes of its length.
struct DeafToLength : FakeJacdacDevice {
    using FakeJacdacDevice::FakeJacdacDevice;
    bool deaf = false;
    std::vector<Bytes> handle(const Bytes& data) override {
        const bool length = Bytes(data.begin() + 4, data.begin() + 12) == id && data[13] == 1 &&
                            data[14] == 0x81 && data[15] == 0x20;
        return deaf && length ? std::vector<Bytes>{} : FakeJacdacDevice::handle(data);
    }
};

static void test_unacked_length_after_a_restart_is_written_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafToLength fake("28a27704d2c2c5e9", {STRIP});
    fake.reg(0x81, {3, 0});
    fake.restarts = 5;
    line.plug(fake);
    JacdacRgbStrip strip(0, 3);
    strip.fill(1, 2, 3);
    fake.restarts = 1;
    fake.reg(0x81, {15, 0});  // back from its restart with its own length
    fake.deaf = true;
    line.announceAll();
    strip.numPixels();
    fake.deaf = false;
    fake.commands.clear();
    TEST_ASSERT_EQUAL_INT(3, strip.numPixels());  // not left configured at 15 without its image
    TEST_ASSERT_EQUAL_UINT32(1, fake.commands.size());
    TEST_ASSERT_TRUE(fake.commands[0] == program({1, 2, 3, 1, 2, 3, 1, 2, 3}));
}

// -- and in the background, without a call of the sketch

static void test_a_restart_runs_the_image_again_without_a_call() {
    OrderedBench bench;
    JacdacRgbStrip strip(0, 2);
    strip.fill(1, 2, 3);
    bench.restart();
    bench.fake.writes.clear();
    jacdacSleep(1200);
    const std::vector<std::pair<char, uint16_t>> expected = {
        {'r', 0x81}, {'r', 0x01}, {'r', 0x07}, {'p', 0}};
    TEST_ASSERT_TRUE(bench.fake.order == expected);
    TEST_ASSERT_TRUE(bench.fake.writes ==
                     (std::vector<Packet>{Packet(1, 0x81, {2, 0}), Packet(1, 0x01, {26}),
                                          Packet(1, 0x07, {60, 0})}));
    TEST_ASSERT_EQUAL_UINT32(1, bench.fake.commands.size());
    TEST_ASSERT_TRUE(bench.fake.commands.back() == program({1, 2, 3, 1, 2, 3}));
    jacdacSleep(3000);  // once
    TEST_ASSERT_EQUAL_UINT32(1, bench.fake.commands.size());
}

static void test_the_background_leaves_the_length_of_a_strip_without_one() {
    OrderedBench bench;
    JacdacRgbStrip strip;
    strip.fill(1, 2, 3);
    bench.restart();
    jacdacSleep(1200);
    const std::vector<std::pair<char, uint16_t>> expected = {{'r', 0x01}, {'r', 0x07}, {'p', 0}};
    TEST_ASSERT_TRUE(bench.fake.order == expected);
    TEST_ASSERT_TRUE(bench.fake.commands.back() == program({1, 2, 3, 1, 2, 3, 1, 2, 3}));
}

static void test_the_background_runs_nothing_before_a_first_image() {
    OrderedBench bench;
    JacdacRgbStrip strip(0, 2);
    strip.setPixel(0, 9, 9, 9);
    bench.restart();
    jacdacSleep(1200);
    const std::vector<std::pair<char, uint16_t>> expected = {{'r', 0x81}, {'r', 0x01}, {'r', 0x07}};
    TEST_ASSERT_TRUE(bench.fake.order == expected);
}

// The longest image: 75 LEDs, 230 bytes of light program in one frame.
static void test_the_background_runs_the_image_of_a_long_strip() {
    OrderedBench bench;
    bench.fake.reg(0x81, {75, 0});
    JacdacRgbStrip strip;
    strip.fill(4, 5, 6);
    bench.fake.restarts = 5;
    bench.line.announceAll();
    bench.fake.restarts = 1;
    bench.fake.commands.clear();
    bench.line.announceAll();
    jacdacSleep(1200);
    TEST_ASSERT_EQUAL_UINT32(1, bench.fake.commands.size());
    Bytes colours;
    for (int k = 0; k < 75; k++) {
        colours.insert(colours.end(), {4, 5, 6});
    }
    TEST_ASSERT_TRUE(bench.fake.commands.back() == program(colours));
}

static void test_a_new_image_after_a_restart_is_not_followed_by_the_old_one() {
    OrderedBench bench;
    JacdacRgbStrip strip(0, 2);
    strip.fill(1, 2, 3);
    bench.restart();
    Jacdac.poll();  // the restart is seen, the old image is queued
    strip.fill(7, 8, 9);
    bench.fake.order.clear();
    jacdacSleep(1200);
    TEST_ASSERT_EQUAL_UINT32(0, bench.fake.order.size());
    TEST_ASSERT_TRUE(bench.fake.commands.back() == program({7, 8, 9, 7, 8, 9}));
}

// The module already had the length asked: the call did not write it, the background does
// not either.
static void test_the_background_writes_the_length_only_if_the_call_had_to() {
    OrderedBench bench;
    JacdacRgbStrip strip(0, 3);
    strip.fill(1, 2, 3);
    bench.restart();
    jacdacSleep(1200);
    const std::vector<std::pair<char, uint16_t>> expected = {{'r', 0x01}, {'r', 0x07}, {'p', 0}};
    TEST_ASSERT_TRUE(bench.fake.order == expected);
}

// Once the call had to write it, it is written at each replay, also after a call that found it
// right (the module may lose it at each restart).
static void test_a_length_written_once_is_replayed_from_then_on() {
    OrderedBench bench;
    JacdacRgbStrip strip(0, 2);
    strip.fill(1, 2, 3);
    bench.restart();
    bench.fake.reg(0x81, {2, 0});  // this time it kept its length
    TEST_ASSERT_EQUAL_INT(2, strip.numPixels());
    bench.restart();
    jacdacSleep(1200);
    const std::vector<std::pair<char, uint16_t>> expected = {
        {'r', 0x81}, {'r', 0x01}, {'r', 0x07}, {'p', 0}};
    TEST_ASSERT_TRUE(bench.fake.order == expected);
}

// The length was not acknowledged at the call after the restart: the background writes it,
// before the settings and the image.
static void test_a_length_not_acknowledged_is_written_in_the_background() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafToLength fake("28a27704d2c2c5e9", {STRIP});
    fake.reg(0x81, {3, 0});
    fake.restarts = 5;
    line.plug(fake);
    JacdacRgbStrip strip(0, 2);
    strip.fill(1, 2, 3);
    fake.restarts = 1;
    fake.reg(0x81, {3, 0});  // back from its restart with its own length
    fake.deaf = true;
    line.announceAll();
    strip.numPixels();
    fake.deaf = false;
    fake.writes.clear();
    fake.commands.clear();
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(fake.writes ==
                     (std::vector<Packet>{Packet(1, 0x81, {2, 0}), Packet(1, 0x01, {26}),
                                          Packet(1, 0x07, {60, 0})}));
    TEST_ASSERT_EQUAL_UINT32(1, fake.commands.size());
    TEST_ASSERT_TRUE(fake.commands[0] == program({1, 2, 3, 1, 2, 3}));
}

// A second object made late, on a strip another object lit: its first call does not take the
// strip over. The brightness asked last is written, and the image of the first object stays.
static void test_a_late_second_object_does_not_take_the_strip_over() {
    OrderedBench bench;
    JacdacRgbStrip a;
    a.setBrightness(80);
    a.fill(1, 2, 3);
    const std::vector<Packet> settings = {Packet(1, 0x01, {204}), Packet(1, 0x07, {60, 0})};
    JacdacRgbStrip b;
    bench.fake.writes.clear();
    TEST_ASSERT_EQUAL_INT(3, b.numPixels());
    TEST_ASSERT_TRUE(bench.fake.writes == settings);
    bench.restart();
    bench.fake.writes.clear();
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(bench.fake.writes == settings);
    TEST_ASSERT_EQUAL_UINT32(1, bench.fake.commands.size());
    TEST_ASSERT_TRUE(bench.fake.commands.back() == program({1, 2, 3, 1, 2, 3, 1, 2, 3}));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_binding_writes_safe_defaults);
    RUN_TEST(test_fill_and_clear);
    RUN_TEST(test_pixels_wait_for_show);
    RUN_TEST(test_a_long_strip_fits_in_one_frame);
    RUN_TEST(test_the_length_can_be_set);
    RUN_TEST(test_the_same_length_is_not_written);
    RUN_TEST(test_the_length_is_limited);
    RUN_TEST(test_the_current_is_shared_with_the_rings);
    RUN_TEST(test_two_objects_of_the_ring_and_a_strip_get_half_each);
    RUN_TEST(test_a_lost_clear_is_sent_again);
    RUN_TEST(test_a_lost_acknowledgement_sends_the_frame_twice);
    RUN_TEST(test_the_length_is_set_again_after_a_restart);
    RUN_TEST(test_brightness);
    RUN_TEST(test_hint_without_a_power_module);
    RUN_TEST(test_missing_strip);
    RUN_TEST(test_a_restart_runs_the_image_again_after_the_cap);
    RUN_TEST(test_a_restart_runs_what_was_shown_not_the_buffer);
    RUN_TEST(test_a_restart_runs_nothing_before_a_first_image);
    RUN_TEST(test_a_new_image_after_a_restart_is_run_alone);
    RUN_TEST(test_an_image_lost_after_a_restart_is_run_again_at_the_next_call);
    RUN_TEST(test_unacked_length_after_a_restart_is_written_again);
    RUN_TEST(test_a_restart_runs_the_image_again_without_a_call);
    RUN_TEST(test_the_background_leaves_the_length_of_a_strip_without_one);
    RUN_TEST(test_the_background_runs_nothing_before_a_first_image);
    RUN_TEST(test_the_background_runs_the_image_of_a_long_strip);
    RUN_TEST(test_a_new_image_after_a_restart_is_not_followed_by_the_old_one);
    RUN_TEST(test_the_background_writes_the_length_only_if_the_call_had_to);
    RUN_TEST(test_a_length_written_once_is_replayed_from_then_on);
    RUN_TEST(test_a_length_not_acknowledged_is_written_in_the_background);
    RUN_TEST(test_a_late_second_object_does_not_take_the_strip_over);
    return UNITY_END();
}
