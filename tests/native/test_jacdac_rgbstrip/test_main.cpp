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
    TEST_ASSERT_EQUAL_STRING("[STeaMi] RGB strip: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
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
    return UNITY_END();
}
