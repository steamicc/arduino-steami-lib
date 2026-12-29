// SPDX-License-Identifier: GPL-3.0-or-later
// RGB Ring, ported from test_jacdac_rgbring_mock.py (micropython-steami-lib).

#include <math.h>
#include <stdio.h>
#include <unity.h>

#include <algorithm>
#include <deque>

#include "JacdacRgbRing.h"
#include "jacdac_test_bus.h"

constexpr uint32_t LED = 0x1609D4F0;
constexpr uint32_t BUTTON = 0x1473A263;

static FakeJacdacDevice ring(const char* id = "943aa9036cc36b98") {
    FakeJacdacDevice d(id, {LED});
    d.reg(0x182, {0x08, 0x00});
    return d;
}

static std::vector<Bytes> pixels(const FakeJacdacDevice& d) {
    std::vector<Bytes> out;
    for (const auto& w : d.writes) {
        if (std::get<0>(w) == 1 && std::get<1>(w) == 0x02) {
            out.push_back(std::get<2>(w));
        }
    }
    return out;
}

static bool wrote(const FakeJacdacDevice& d, uint16_t reg, const Bytes& value) {
    return std::find(d.writes.begin(), d.writes.end(),
                     std::make_tuple<uint8_t, uint16_t, Bytes>(1, uint16_t(reg), Bytes(value))) !=
           d.writes.end();
}

using Write = std::tuple<uint8_t, uint16_t, Bytes>;

static Write write(uint16_t reg, const Bytes& value) {
    return Write(1, reg, value);
}

static Bytes repeat(const Bytes& rgb, int n) {
    Bytes out;
    for (int k = 0; k < n; k++) {
        out.insert(out.end(), rgb.begin(), rgb.end());
    }
    return out;
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_binding_writes_safe_defaults() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    line.plug(fake);
    TEST_ASSERT_EQUAL_INT(8, JacdacRgbRing().numPixels());
    TEST_ASSERT_TRUE(wrote(fake, 0x01, {26}));
    TEST_ASSERT_TRUE(wrote(fake, 0x07, {60, 0}));
}

static void test_fill_and_clear_are_immediate() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
    TEST_ASSERT_TRUE(pixels(fake)[0] == repeat({0, 0, 255}, 8));
    r.clear();
    TEST_ASSERT_TRUE(pixels(fake).back() == Bytes(24, 0));
}

static void test_set_pixel_waits_for_show() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(1, 2, 3);
    r.setPixel(0, 255, 0, 0);
    r.setPixel(7, 0, 255, 0);
    r.setPixel(3, 0, 0, 255);
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
    r.show();
    Bytes expected = repeat({1, 2, 3}, 8);
    expected[0] = 255;
    expected[1] = 0;
    expected[2] = 0;
    expected[21] = 0;
    expected[22] = 255;
    expected[23] = 0;
    expected[9] = 0;
    expected[10] = 0;
    expected[11] = 255;
    TEST_ASSERT_TRUE(pixels(fake).back() == expected);
}

static void test_nan_arguments_are_ignored() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    line.plug(fake);
    JacdacRgbRing r;
    r.numPixels();
    size_t before = fake.writes.size();
    r.fill(0, 0, NAN);
    r.setPixel(1, NAN, 0, 0);
    r.setPixel(NAN, 1, 1, 1);
    r.setBrightness(NAN);
    r.show();
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());  // show() sent the untouched buffer
    TEST_ASSERT_TRUE(pixels(fake)[0] == Bytes(24, 0));
    TEST_ASSERT_EQUAL_UINT(before + 1, fake.writes.size());
}

static void test_values_are_clamped() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(-5, 300, 127.6f);
    TEST_ASSERT_TRUE(pixels(fake).back() == repeat({0, 255, 128}, 8));
    r.setBrightness(150);
    TEST_ASSERT_TRUE(fake.writes.back() == write(0x01, {255}));
    r.setBrightness(-1);
    TEST_ASSERT_TRUE(fake.writes.back() == write(0x01, {0}));
    r.setPixel(99, 1, 1, 1);
    r.setPixel(-1, 1, 1, 1);
    r.show();
    TEST_ASSERT_TRUE(pixels(fake).back() == repeat({0, 255, 128}, 8));
}

static void test_budget_is_shared() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice a = ring("aa00000000000001");
    FakeJacdacDevice b = ring("bb00000000000002");
    line.plug(a);
    line.plug(b);
    JacdacRgbRing ringA(0);
    JacdacRgbRing ringB(1);
    ringA.numPixels();
    ringB.numPixels();
    auto half = write(0x07, {30, 0});
    TEST_ASSERT_TRUE(a.writes.back() == half);
    TEST_ASSERT_TRUE(b.writes.back() == half);
    line.unplug(b);
    delay(2001);
    ringA.clear();
    auto full = write(0x07, {60, 0});
    size_t n = a.writes.size();
    TEST_ASSERT_TRUE(a.writes[n - 1] == full || a.writes[n - 2] == full);
}

// Two objects of the same ring are one module: it keeps the whole budget.
static void test_two_objects_of_one_ring_keep_the_whole_budget() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    line.plug(fake);
    JacdacRgbRing first;
    JacdacRgbRing second;
    TEST_ASSERT_EQUAL_INT(8, first.numPixels());
    TEST_ASSERT_EQUAL_INT(8, second.numPixels());
    first.clear();
    second.clear();
    TEST_ASSERT_FALSE(wrote(fake, 0x07, {30, 0}));
    TEST_ASSERT_TRUE(fake.registers[std::make_pair(uint8_t(1), uint16_t(0x07))] == (Bytes{60, 0}));
}

static Bytes cap(FakeJacdacDevice& d) {
    return d.registers[std::make_pair(uint8_t(1), uint16_t(0x07))];
}

// A ring whose object was destroyed may stay lit: it is counted as long as it is on the bus.
static void test_a_ring_without_its_object_keeps_its_share() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice a = ring("aa00000000000001");
    FakeJacdacDevice b = ring("bb00000000000002");
    line.plug(a);
    line.plug(b);
    JacdacRgbRing ringB(1);
    {
        JacdacRgbRing ringA(0);
        ringA.fill(255, 255, 255);
        ringB.numPixels();
        TEST_ASSERT_TRUE(cap(a) == (Bytes{30, 0}));
        TEST_ASSERT_TRUE(cap(b) == (Bytes{30, 0}));
    }
    ringB.clear();
    TEST_ASSERT_TRUE(cap(a) == (Bytes{30, 0}));
    TEST_ASSERT_TRUE(cap(b) == (Bytes{30, 0}));
    line.unplug(a);
    delay(2001);
    ringB.clear();  // gone from the bus: the whole budget
    TEST_ASSERT_TRUE(cap(b) == (Bytes{60, 0}));
}

// It had the whole budget: its cap is lowered when another ring gets an object.
static void test_a_ring_without_its_object_gives_a_share_to_a_new_one() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice a = ring("cc00000000000003");
    FakeJacdacDevice b = ring("dd00000000000004");
    line.plug(a);
    line.plug(b);
    JacdacRgbRing(0).fill(255, 255, 255);
    TEST_ASSERT_TRUE(cap(a) == (Bytes{60, 0}));
    JacdacRgbRing ringB(1);
    TEST_ASSERT_EQUAL_INT(8, ringB.numPixels());
    TEST_ASSERT_TRUE(cap(a) == (Bytes{30, 0}));
    TEST_ASSERT_TRUE(cap(b) == (Bytes{30, 0}));
}

// A new bus knows no light: a ring that got an object on the bus before is not counted, even
// still plugged.
static void test_a_new_bus_forgets_the_lights() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice a = ring("ee00000000000005");
    FakeJacdacDevice b = ring("ff00000000000006");
    line.plug(a);
    line.plug(b);
    JacdacRgbRing(0).fill(255, 255, 255);
    TEST_ASSERT_TRUE(cap(a) == (Bytes{60, 0}));
    jacdacFresh(line);
    JacdacRgbRing ringB(1);
    TEST_ASSERT_EQUAL_INT(8, ringB.numPixels());
    TEST_ASSERT_TRUE(cap(b) == (Bytes{60, 0}));
    TEST_ASSERT_TRUE(cap(a) == (Bytes{60, 0}));
}

// A module restarted with another firmware keeps its id but has no LED service: not a light
// any more, it takes no share, and its cap is not written at the index its LEDs had.
static void test_a_ring_restarted_as_another_kind_is_not_counted() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice a = ring("aa00000000000001");
    FakeJacdacDevice b = ring("bb00000000000002");
    a.restarts = 3;
    line.plug(a);
    line.plug(b);
    JacdacRgbRing ringA(0);
    JacdacRgbRing ringB(1);
    ringA.numPixels();
    ringB.numPixels();
    TEST_ASSERT_TRUE(cap(a) == (Bytes{30, 0}));
    TEST_ASSERT_TRUE(cap(b) == (Bytes{30, 0}));
    a.restarts = 1;
    a.services = {BUTTON};
    line.announceAll();
    const size_t before = a.writes.size();
    ringB.clear();
    TEST_ASSERT_TRUE(cap(b) == (Bytes{60, 0}));
    TEST_ASSERT_EQUAL_UINT(before, a.writes.size());
}

// The table of lights has a place for each device the bus can hold. With every place taken by
// rings unplugged since, a new ring is still counted and capped at its first call.
static void test_a_new_ring_is_capped_after_a_table_of_rings_gone() {
    FakeJacdacLine line;
    jacdacFresh(line);
    std::deque<FakeJacdacDevice> gone;
    for (int k = 0; k < JACDAC_MAX_DEVICES; k++) {
        char id[2 * JACDAC_ID_SIZE + 1];
        snprintf(id, sizeof(id), "a0000000000000%02x", k);
        gone.push_back(ring(id));
        line.plug(gone.back());
    }
    for (int k = 0; k < JACDAC_MAX_DEVICES; k++) {
        TEST_ASSERT_EQUAL_INT(8, JacdacRgbRing(k).numPixels());
    }
    TEST_ASSERT_TRUE(cap(gone.front()) == (Bytes{60 / JACDAC_MAX_DEVICES, 0}));
    for (FakeJacdacDevice& d : gone) {
        line.unplug(d);
    }
    delay(2001);
    Jacdac.poll();  // the bus forgets them: a place for the new one
    FakeJacdacDevice fake = ring("bb00000000000002");
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(1, 2, 3);
    TEST_ASSERT_TRUE(fake.writes.back() == write(0x02, repeat({1, 2, 3}, 8)));
    TEST_ASSERT_TRUE(wrote(fake, 0x07, {60, 0}));
}

static void test_missing_ring_does_nothing() {
    FakeJacdacLine line;
    jacdacFresh(line);
    size_t sent = line.sent.size();
    JacdacRgbRing r;
    r.fill(255, 0, 0);
    r.setPixel(0, 255, 0, 0);
    r.show();
    r.setBrightness(50);
    TEST_ASSERT_EQUAL_INT(0, r.numPixels());
    TEST_ASSERT_EQUAL_STRING("[STeaMi] RGB ring: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
    TEST_ASSERT_EQUAL_UINT(sent, line.sent.size());
}

static void test_restart_rewrites_settings() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    fake.restarts = 5;
    line.plug(fake);
    JacdacRgbRing r;
    r.setBrightness(50);
    fake.writes.clear();
    fake.restarts = 1;
    line.announceAll();
    r.numPixels();
    TEST_ASSERT_TRUE(wrote(fake, 0x01, {128}));
    TEST_ASSERT_TRUE(wrote(fake, 0x07, {60, 0}));
}

static void test_restart_seen_while_idle_rewrites_settings() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    fake.restarts = 5;
    line.plug(fake);
    JacdacRgbRing r;
    r.setBrightness(50);
    fake.writes.clear();
    fake.restarts = 1;  // a reset, then the counter climbs back while the program waits
    line.announceAll();
    fake.restarts = 5;
    delay(3000);
    r.fill(255, 255, 255);
    TEST_ASSERT_TRUE(wrote(fake, 0x01, {128}));
    TEST_ASSERT_TRUE(wrote(fake, 0x07, {60, 0}));
}

static void test_unanswered_pixel_count_is_asked_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    fake.silent = true;
    line.plug(fake);
    JacdacRgbRing r;
    TEST_ASSERT_EQUAL_INT(0, r.numPixels());
    fake.silent = false;
    r.fill(0, 0, 255);
    TEST_ASSERT_TRUE(pixels(fake).back() == repeat({0, 0, 255}, 8));
}

static void test_unacked_settings_are_written_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    fake.acks = false;
    line.plug(fake);
    JacdacRgbRing r;
    r.numPixels();
    fake.acks = true;
    fake.writes.clear();
    r.clear();
    TEST_ASSERT_TRUE(wrote(fake, 0x01, {26}));
    TEST_ASSERT_TRUE(wrote(fake, 0x07, {60, 0}));
}

static void test_float_index_and_infinite_values() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    line.plug(fake);
    JacdacRgbRing r;
    r.setPixel(2.7f, 1, 1, 1);
    r.show();
    Bytes last = pixels(fake).back();
    TEST_ASSERT_TRUE(Bytes(last.begin() + 6, last.begin() + 9) == Bytes({1, 1, 1}));
    r.fill(INFINITY, 0, 0);
    r.setPixel(INFINITY, 1, 1, 1);
    r.setBrightness(-INFINITY);
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
}

// -- what was shown comes back after a restart

/// A ring that restarts: it forgets what it was told, and its announce counter starts again.
static void restart(FakeJacdacLine& line, FakeJacdacDevice& fake) {
    fake.restarts = 5;  // a real restart each time: the counter climbs, then falls
    line.announceAll();
    fake.restarts = 1;
    fake.writes.clear();
    line.announceAll();
}

static FakeJacdacDevice oldRing(const char* id = "943aa9036cc36b98") {
    FakeJacdacDevice d = ring(id);
    d.restarts = 5;
    return d;
}

static void test_a_restart_shows_the_image_again_after_the_cap() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    r.numPixels();
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({0, 0, 255}, 8))}));
    r.numPixels();  // once
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
}

static void test_a_restart_shows_what_was_shown_not_the_buffer() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(1, 2, 3);
    r.setPixel(0, 255, 0, 0);  // not shown yet
    restart(line, fake);
    r.setPixel(1, 0, 255, 0);
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
    TEST_ASSERT_TRUE(pixels(fake)[0] == repeat({1, 2, 3}, 8));
    r.show();  // the buffer kept both pixels
    Bytes expected = repeat({1, 2, 3}, 8);
    expected[0] = 255;
    expected[1] = 0;
    expected[2] = 0;
    expected[3] = 0;
    expected[4] = 255;
    expected[5] = 0;
    TEST_ASSERT_TRUE(pixels(fake).back() == expected);
}

static void test_a_restart_shows_nothing_before_a_first_image() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.setPixel(0, 255, 0, 0);
    restart(line, fake);
    r.numPixels();
    TEST_ASSERT_TRUE(wrote(fake, 0x07, {60, 0}));
    TEST_ASSERT_EQUAL_UINT(0, pixels(fake).size());
}

static void test_a_new_object_shows_nothing_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing().fill(0, 0, 255);
    restart(line, fake);
    JacdacRgbRing r;
    r.numPixels();
    TEST_ASSERT_TRUE(wrote(fake, 0x07, {60, 0}));
    TEST_ASSERT_EQUAL_UINT(0, pixels(fake).size());
}

static void test_a_new_image_after_a_restart_is_sent_alone() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    r.fill(255, 0, 0);
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());  // not the old image first
    TEST_ASSERT_TRUE(pixels(fake)[0] == repeat({255, 0, 0}, 8));
    r.setPixel(0, 0, 255, 0);
    restart(line, fake);
    r.show();  // the same for show() as the first call
    Bytes expected = repeat({255, 0, 0}, 8);
    expected[0] = 0;
    expected[1] = 255;
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
    TEST_ASSERT_TRUE(pixels(fake)[0] == expected);
}

// Accepted: setPixel() as the first call shows the old image, then show() sends the new one.
static void test_set_pixel_after_a_restart_shows_the_old_image_first() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(255, 0, 0);
    restart(line, fake);
    r.setPixel(0, 0, 255, 0);
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
    TEST_ASSERT_TRUE(pixels(fake)[0] == repeat({255, 0, 0}, 8));
    r.show();
    Bytes expected = repeat({255, 0, 0}, 8);
    expected[0] = 0;
    expected[1] = 255;
    TEST_ASSERT_EQUAL_UINT(2, pixels(fake).size());
    TEST_ASSERT_TRUE(pixels(fake)[1] == expected);
}

static void test_a_new_image_asked_without_the_module_forgets_the_old_one() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    line.plug(fake);
    for (bool byFill : {true, false}) {
        JacdacRgbRing r;
        r.fill(0, 0, 255);
        line.unplug(fake);
        delay(2001);
        if (byFill) {
            r.fill(255, 0, 0);  // lost: no module
        } else {
            r.show();
        }
        fake.writes.clear();
        line.plug(fake);
        TEST_ASSERT_EQUAL_INT(8, r.numPixels());
        TEST_ASSERT_EQUAL_UINT(0, pixels(fake).size());  // nothing stale comes back
    }
}

/// A ring that can lose the writes of one register.
struct DeafRing : FakeJacdacDevice {
    using FakeJacdacDevice::FakeJacdacDevice;
    uint8_t deaf = 0;  // the register, 0 for none
    std::vector<Bytes> handle(const Bytes& data) override {
        const bool lost = Bytes(data.begin() + 4, data.begin() + 12) == id && data[13] == 1 &&
                          data[14] == deaf && data[15] == 0x20;
        return deaf != 0 && lost ? std::vector<Bytes>{} : FakeJacdacDevice::handle(data);
    }
};

static DeafRing deafRing() {
    DeafRing d("943aa9036cc36b98", {LED});
    d.reg(0x182, {0x08, 0x00});
    d.restarts = 5;
    return d;
}

// The brightness is acknowledged, the cap alone is not: the ring stays dark.
static void test_image_waits_for_an_acknowledged_power_cap() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafRing fake = deafRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    fake.deaf = 0x07;
    r.numPixels();
    TEST_ASSERT_TRUE(wrote(fake, 0x01, {26}));
    TEST_ASSERT_EQUAL_UINT(0, pixels(fake).size());
    fake.deaf = 0;
    r.numPixels();
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
    TEST_ASSERT_TRUE(pixels(fake)[0] == repeat({0, 0, 255}, 8));
}

static void test_unacked_new_image_after_a_restart_is_sent_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafRing fake = deafRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    fake.deaf = 0x02;
    r.fill(255, 0, 0);  // the ring just restarted does not acknowledge it
    fake.deaf = 0;
    fake.writes.clear();
    r.numPixels();
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());  // not left dark and configured
    TEST_ASSERT_TRUE(pixels(fake)[0] == repeat({255, 0, 0}, 8));
    r.numPixels();
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
}

static void test_an_image_not_acknowledged_is_shown_again_at_the_next_call() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafRing fake = deafRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    fake.deaf = 0x02;
    r.numPixels();
    TEST_ASSERT_EQUAL_UINT(0, pixels(fake).size());
    fake.deaf = 0;
    r.numPixels();
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
    TEST_ASSERT_TRUE(pixels(fake)[0] == repeat({0, 0, 255}, 8));
}

// The image belongs to the object: a ring of the same size that replaces the first one shows it.
static void test_a_replacement_ring_shows_the_image() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice a = ring("ee00000000000005");
    FakeJacdacDevice b = ring("ff00000000000006");
    line.plug(a);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    line.unplug(a);
    delay(2001);
    line.plug(b);
    r.numPixels();
    TEST_ASSERT_EQUAL_UINT(1, pixels(b).size());
    TEST_ASSERT_TRUE(pixels(b)[0] == repeat({0, 0, 255}, 8));
}

static void test_image_of_another_size_is_not_sent() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice a = ring("ee00000000000007");
    FakeJacdacDevice b("ff00000000000008", {LED});
    b.reg(0x182, {0x0C, 0x00});
    line.plug(a);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    line.unplug(a);
    delay(2001);
    line.plug(b);
    TEST_ASSERT_EQUAL_INT(12, r.numPixels());
    TEST_ASSERT_EQUAL_UINT(0, pixels(b).size());
    b.restarts = 5;  // and its restarts show nothing either
    line.announceAll();
    b.restarts = 1;
    line.announceAll();
    TEST_ASSERT_EQUAL_INT(12, r.numPixels());
    TEST_ASSERT_EQUAL_UINT(0, pixels(b).size());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_binding_writes_safe_defaults);
    RUN_TEST(test_fill_and_clear_are_immediate);
    RUN_TEST(test_set_pixel_waits_for_show);
    RUN_TEST(test_nan_arguments_are_ignored);
    RUN_TEST(test_values_are_clamped);
    RUN_TEST(test_budget_is_shared);
    RUN_TEST(test_two_objects_of_one_ring_keep_the_whole_budget);
    RUN_TEST(test_a_ring_without_its_object_keeps_its_share);
    RUN_TEST(test_a_ring_without_its_object_gives_a_share_to_a_new_one);
    RUN_TEST(test_a_new_bus_forgets_the_lights);
    RUN_TEST(test_a_ring_restarted_as_another_kind_is_not_counted);
    RUN_TEST(test_a_new_ring_is_capped_after_a_table_of_rings_gone);
    RUN_TEST(test_missing_ring_does_nothing);
    RUN_TEST(test_restart_rewrites_settings);
    RUN_TEST(test_restart_seen_while_idle_rewrites_settings);
    RUN_TEST(test_unanswered_pixel_count_is_asked_again);
    RUN_TEST(test_unacked_settings_are_written_again);
    RUN_TEST(test_float_index_and_infinite_values);
    RUN_TEST(test_a_restart_shows_the_image_again_after_the_cap);
    RUN_TEST(test_a_restart_shows_what_was_shown_not_the_buffer);
    RUN_TEST(test_a_restart_shows_nothing_before_a_first_image);
    RUN_TEST(test_a_new_object_shows_nothing_again);
    RUN_TEST(test_a_new_image_after_a_restart_is_sent_alone);
    RUN_TEST(test_set_pixel_after_a_restart_shows_the_old_image_first);
    RUN_TEST(test_a_new_image_asked_without_the_module_forgets_the_old_one);
    RUN_TEST(test_image_waits_for_an_acknowledged_power_cap);
    RUN_TEST(test_unacked_new_image_after_a_restart_is_sent_again);
    RUN_TEST(test_an_image_not_acknowledged_is_shown_again_at_the_next_call);
    RUN_TEST(test_a_replacement_ring_shows_the_image);
    RUN_TEST(test_image_of_another_size_is_not_sent);
    return UNITY_END();
}
