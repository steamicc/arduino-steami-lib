// SPDX-License-Identifier: GPL-3.0-or-later
// RGB Ring, ported from test_jacdac_rgbring_mock.py (micropython-steami-lib).

#include <math.h>
#include <stdio.h>
#include <unity.h>

#include <algorithm>
#include <deque>

#include "JacdacRgbRing.h"
#include "JacdacServo.h"
#include "jacdac_test_bus.h"

constexpr uint32_t LED = 0x1609D4F0;
constexpr uint32_t BUTTON = 0x1473A263;
constexpr uint32_t SERVO = 0x12FC9103;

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

// The same module, back as a servo: what the bus keeps for its new service, at the index its LEDs
// had, is not the state of the light. Dropping the light leaves it there.
static void test_a_ring_back_as_a_servo_keeps_the_angle_in_the_background() {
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
    a.restarts = 1;
    a.services = {SERVO};
    line.announceAll();
    JacdacServo servo(0, 1);
    servo.setAngle(30);
    ringB.clear();  // drops the light that the module was
    jacdacSleep(1200);
    a.restarts = 5;  // a restart: the counter climbs, then falls
    line.announceAll();
    a.restarts = 1;
    a.writes.clear();
    line.announceAll();
    jacdacSleep(3000);
    const std::tuple<uint8_t, uint16_t, Bytes> angle(1, 0x02, fakeJacdacU32(30 * 65536));
    TEST_ASSERT_TRUE(std::find(a.writes.begin(), a.writes.end(), angle) != a.writes.end());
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

// -- and in the background, without a call of the sketch

static void test_a_restart_shows_the_image_again_without_a_call() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    jacdacSleep(1200);
    restart(line, fake);
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({0, 0, 255}, 8))}));
    jacdacSleep(3000);  // once
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
}

static void test_the_background_shows_what_was_shown_not_the_buffer() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.setBrightness(50);
    r.fill(1, 2, 3);
    r.setPixel(0, 255, 0, 0);  // not shown yet
    restart(line, fake);
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {128}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({1, 2, 3}, 8))}));
}

static void test_the_background_shows_nothing_before_a_first_image() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.setPixel(0, 255, 0, 0);
    restart(line, fake);
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0})}));
}

static void test_the_background_writes_nothing_once_the_object_is_gone() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    {
        JacdacRgbRing r;
        r.fill(0, 0, 255);
        restart(line, fake);
        Jacdac.poll();  // the restart is seen, the image is queued
    }
    jacdacSleep(1200);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
}

// A second ring came after the image of the first one: the cap sent again is the present share.
static void test_the_background_caps_the_current_at_the_present_share() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice first = oldRing("1111111111111111");
    line.plug(first);
    JacdacRgbRing a(0);
    a.fill(0, 0, 255);
    TEST_ASSERT_TRUE(wrote(first, 0x07, {60, 0}));
    FakeJacdacDevice second = oldRing("2222222222222222");
    line.plug(second);
    JacdacRgbRing b(1);
    b.fill(255, 0, 0);
    restart(line, first);
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(first.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {30, 0}),
                                                         write(0x02, repeat({0, 0, 255}, 8))}));
}

// What the sketch asks after the restart wins: the old image queued does not come after it.
static void test_a_new_image_after_a_restart_is_not_followed_by_the_old_one() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    Jacdac.poll();  // the restart is seen, the old image is queued
    delay(100);
    TEST_ASSERT_TRUE(Jacdac.replayDue());
    r.fill(255, 0, 0);
    TEST_ASSERT_FALSE(Jacdac.replayDue());
    fake.writes.clear();
    jacdacSleep(1200);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
}

// The same in the middle of a replay: the frames left are given up.
static void test_a_call_in_the_middle_of_a_replay_takes_over() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    for (int ms = 0; ms < 1200 && fake.writes.empty(); ms++) {
        jacdacSleep(1);
    }
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());  // the brightness went, two frames are left
    r.fill(255, 0, 0);
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
    jacdacSleep(1200);
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
    TEST_ASSERT_TRUE(pixels(fake)[0] == repeat({255, 0, 0}, 8));
}

static void test_the_background_forgets_an_image_replaced_without_the_module() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    line.unplug(fake);
    jacdacSleep(2500);
    r.fill(255, 0, 0);  // lost: no module
    fake.writes.clear();
    line.plug(fake);
    jacdacSleep(1200);
    TEST_ASSERT_EQUAL_UINT(0, pixels(fake).size());  // nothing stale comes back
}

static void test_a_ring_plugged_back_shows_its_image_without_a_call() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    line.unplug(fake);
    jacdacSleep(2500);
    fake.writes.clear();
    line.plug(fake);
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({0, 0, 255}, 8))}));
}

// Another ring in its place gets nothing in the background: the next call of the object looks
// at its number of LEDs first.
static void test_a_replacement_ring_waits_for_a_call() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    line.unplug(fake);
    FakeJacdacDevice other = ring("aaaaaaaaaaaaaaaa");
    line.plug(other);
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT(0, other.writes.size());
    TEST_ASSERT_EQUAL_INT(8, r.numPixels());
    TEST_ASSERT_EQUAL_UINT(1, pixels(other).size());
}

// The background is not acknowledged: the next call writes everything again, with its answers.
static void test_the_next_call_after_a_background_replay_writes_it_all_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    jacdacSleep(1200);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    TEST_ASSERT_EQUAL_INT(8, r.numPixels());
    TEST_ASSERT_EQUAL_UINT(6, fake.writes.size());
    TEST_ASSERT_TRUE(fake.writes.back() == write(0x02, repeat({0, 0, 255}, 8)));
    r.numPixels();
    jacdacSleep(1200);
    TEST_ASSERT_EQUAL_UINT(6, fake.writes.size());
}

// The interrupt in the middle of fill(): it sends nothing, the image is not half written.
static void test_the_background_stays_out_of_a_method() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    FakeJacdacDevice other = oldRing("aaaaaaaaaaaaaaaa");
    line.plug(fake);
    line.plug(other);
    JacdacRgbRing a(1);
    JacdacRgbRing b(0);
    a.fill(0, 0, 255);
    b.fill(1, 1, 1);
    restart(line, fake);
    Jacdac.poll();
    delay(100);
    TEST_ASSERT_TRUE(Jacdac.replayDue());
    const int before = line.sentFromIsr;
    line.onRead = [] { Jacdac.tickFromIsr(); };
    b.fill(2, 2, 2);
    b.setPixel(0, 3, 3, 3);
    b.show();
    b.setBrightness(20);
    b.numPixels();
    line.onRead = nullptr;
    TEST_ASSERT_EQUAL_INT(before, line.sentFromIsr);
}

// -- the background and what the module did not acknowledge, or lost

// The ring is deaf right after its announce: the single call of the sketch gets no answer. What
// the background has to write stays due.
static void test_a_call_without_an_answer_leaves_the_background_its_writes() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    fake.silent = true;
    TEST_ASSERT_EQUAL_INT(8, r.numPixels());  // the count it knew; nothing could be written
    fake.silent = false;
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    jacdacSleep(1200);  // no other call
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({0, 0, 255}, 8))}));
}

// The cap was not acknowledged at the call: the background writes it, before the pixels.
static void test_a_cap_not_acknowledged_is_written_in_the_background_before_the_pixels() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafRing fake = deafRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    fake.deaf = 0x07;
    r.numPixels();
    TEST_ASSERT_EQUAL_UINT(0, pixels(fake).size());
    fake.deaf = 0;
    fake.writes.clear();
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({0, 0, 255}, 8))}));
}

// No restart at all: an image that the ring did not acknowledge goes again in the background.
static void test_an_image_not_acknowledged_is_shown_in_the_background() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafRing fake = deafRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.numPixels();
    fake.deaf = 0x02;
    r.fill(0, 0, 255);
    fake.deaf = 0;
    fake.writes.clear();
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({0, 0, 255}, 8))}));
    jacdacSleep(5000);  // once
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
}

// The call after the restart got all its answers: the background has nothing left to write.
static void test_a_call_that_wrote_it_all_leaves_nothing_to_the_background() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    Jacdac.poll();  // the restart is seen, the image is queued
    TEST_ASSERT_EQUAL_INT(8, r.numPixels());
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    TEST_ASSERT_FALSE(Jacdac.replayDue());
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
}

// A frame of the background is lost (no acknowledgement there): the cap is missing until the
// next call of the object, which writes everything again with its answers.
static void test_a_cap_lost_in_the_background_is_written_at_the_next_call() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafRing fake = deafRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    fake.deaf = 0x07;
    jacdacSleep(1200);
    TEST_ASSERT_FALSE(wrote(fake, 0x07, {60, 0}));
    fake.deaf = 0;
    fake.writes.clear();
    r.numPixels();
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({0, 0, 255}, 8))}));
}

// -- the last value asked

static void test_the_background_writes_a_brightness_changed_without_the_ring() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    line.plug(fake);
    JacdacRgbRing r;
    r.setBrightness(100);
    r.fill(0, 0, 255);
    line.unplug(fake);
    jacdacSleep(3000);
    r.setBrightness(5);  // no ring to write it to
    fake.writes.clear();
    line.plug(fake);
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {13}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({0, 0, 255}, 8))}));
}

static void test_the_background_forgets_an_image_replaced_by_show_without_the_module() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    line.unplug(fake);
    jacdacSleep(2500);
    r.setPixel(0, 255, 0, 0);
    r.show();  // lost: no module
    fake.writes.clear();
    line.plug(fake);
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0})}));
}

// Two objects for one ring: one state for the ring, the last image asked, written once.
static void test_two_objects_of_one_ring_are_replayed_once_with_the_last_image() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing a;
    JacdacRgbRing b;
    a.fill(255, 0, 0);
    b.fill(0, 0, 255);
    restart(line, fake);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({0, 0, 255}, 8))}));
}

// The first object changes the brightness after the second one changed the image. The ring
// keeps one state: the image of the second object, the one it shows, with that brightness. The
// old image of the first object is never written back, by the background or by its next call.
static void test_a_brightness_from_a_displaced_object_keeps_the_image_shown() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing a;
    JacdacRgbRing b;
    a.fill(255, 0, 0);
    b.fill(0, 0, 255);
    a.setBrightness(50);
    const std::vector<Write> blue = {write(0x01, {128}), write(0x07, {60, 0}),
                                     write(0x02, repeat({0, 0, 255}, 8))};
    restart(line, fake);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(fake.writes == blue);
    a.numPixels();  // its next call writes the settings, not its old image
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
    TEST_ASSERT_TRUE(fake.writes.back() == write(0x07, {60, 0}));
    restart(line, fake);  // and the ring is not left dark after that call
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(fake.writes == blue);
}

// That brightness is not acknowledged: the background writes the whole list again, as for a
// write of the object that holds the image.
static void test_an_unacked_brightness_from_a_displaced_object_is_written_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafRing fake = deafRing();
    line.plug(fake);
    JacdacRgbRing a;
    JacdacRgbRing b;
    a.fill(255, 0, 0);
    b.fill(0, 0, 255);
    fake.deaf = 0x01;
    a.setBrightness(50);
    fake.deaf = 0;
    fake.writes.clear();
    jacdacSleep(300);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {128}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({0, 0, 255}, 8))}));
}

// The call of the displaced object that follows a restart writes the brightness asked last for
// the ring, by the other object here, and leaves the image to the background.
static void test_a_displaced_object_called_after_a_restart_writes_the_last_brightness() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing a;
    JacdacRgbRing b;
    a.fill(255, 0, 0);
    b.fill(0, 0, 255);
    b.setBrightness(100);
    restart(line, fake);
    Jacdac.poll();
    TEST_ASSERT_EQUAL_INT(8, a.numPixels());
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {255}), write(0x07, {60, 0})}));
    fake.writes.clear();
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {255}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({0, 0, 255}, 8))}));
}

// The object that held the image is destroyed: the brightness of the other one is kept alone,
// with the cap. No image of an object that is gone, nor the old one of this object.
static void test_a_displaced_object_left_alone_keeps_the_settings() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing a;
    a.fill(255, 0, 0);
    {
        JacdacRgbRing b;
        b.fill(0, 0, 255);
    }
    a.setBrightness(50);
    restart(line, fake);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {128}), write(0x07, {60, 0})}));
}

// The same when its next call follows a restart: the settings, not the image that the other
// object had replaced.
static void test_a_displaced_object_left_alone_does_not_show_its_old_image() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing a;
    a.fill(255, 0, 0);
    {
        JacdacRgbRing b;
        b.fill(0, 0, 255);
    }
    restart(line, fake);
    Jacdac.poll();
    TEST_ASSERT_EQUAL_INT(8, a.numPixels());
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0})}));
    restart(line, fake);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0})}));
}

// The displaced object takes the ring back with an image: the brightness replayed is the one
// asked last for the ring, by the other object, not the one this object asked before.
static void test_an_object_that_takes_a_ring_back_replays_its_last_brightness() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing a;
    JacdacRgbRing b;
    a.setBrightness(10);
    b.fill(0, 0, 255);
    b.setBrightness(100);
    a.fill(255, 0, 0);
    restart(line, fake);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {255}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({255, 0, 0}, 8))}));
}

// -- a budget shared again without the ring

// The second ring is away when the first one takes the whole budget. Back, it is not written to
// in the background: its old half and the whole of the first one would be too much, and the
// cap it would get is not its share. Its object's next call shares the budget again.
static void test_a_ring_back_after_the_budget_was_shared_without_it_waits_for_a_call() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice first = ring("1111111111111111");
    FakeJacdacDevice second = ring("2222222222222222");
    line.plug(first);
    line.plug(second);
    JacdacRgbRing a(0);
    JacdacRgbRing b(1);
    a.fill(0, 0, 255);
    b.fill(255, 0, 0);
    TEST_ASSERT_TRUE(wrote(second, 0x07, {30, 0}));
    line.unplug(second);
    jacdacSleep(2500);
    a.fill(0, 255, 0);
    TEST_ASSERT_TRUE(wrote(first, 0x07, {60, 0}));  // alone: the whole budget
    second.writes.clear();
    line.plug(second);
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT(0, second.writes.size());
    TEST_ASSERT_EQUAL_INT(8, b.numPixels());
    TEST_ASSERT_TRUE(second.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {30, 0}),
                                                          write(0x02, repeat({255, 0, 0}, 8))}));
    TEST_ASSERT_TRUE(first.writes.back() == write(0x07, {30, 0}));
}

// The ring was away, but no object was called meanwhile: the budget is still shared with it.
static void test_a_ring_back_while_the_budget_is_still_shared_is_replayed() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice first = ring("1111111111111111");
    FakeJacdacDevice second = ring("2222222222222222");
    line.plug(first);
    line.plug(second);
    JacdacRgbRing a(0);
    JacdacRgbRing b(1);
    a.fill(0, 0, 255);
    b.fill(255, 0, 0);
    line.unplug(second);
    jacdacSleep(2500);
    second.writes.clear();
    line.plug(second);
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(second.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {30, 0}),
                                                          write(0x02, repeat({255, 0, 0}, 8))}));
}

// -- restarts in a row

// A ring that bounces when it is plugged: two restarts in 0.35 s. It is lit again, 2 s later.
static void test_a_ring_that_restarts_twice_in_a_row_is_lit_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    Jacdac.poll();
    jacdacSleep(350);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    restart(line, fake);
    Jacdac.poll();
    jacdacSleep(1700);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    jacdacSleep(700);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({0, 0, 255}, 8))}));
}

// Whatever the moments of the restarts, the ring never gets its pixels without its cap first.
static void test_no_pixels_without_the_cap_whenever_the_ring_restarts() {
    for (int after = 1; after <= 3; after++) {  // a restart after that many replayed frames
        FakeJacdacLine line;
        jacdacFresh(line);
        FakeJacdacDevice fake = oldRing();
        line.plug(fake);
        JacdacRgbRing r;
        r.fill(0, 0, 255);
        restart(line, fake);
        for (int ms = 0; ms < 1200 && fake.writes.size() < static_cast<size_t>(after); ms++) {
            jacdacSleep(1);
        }
        TEST_ASSERT_EQUAL_UINT(after, fake.writes.size());
        restart(line, fake);
        jacdacSleep(3000);
        TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0}),
                                                            write(0x02, repeat({0, 0, 255}, 8))}));
    }
}

// A ring that restarts each time it is lit (not enough current): three replays, then the
// background leaves it dark until the sketch calls the object.
static void test_a_ring_that_keeps_restarting_is_replayed_three_times() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    size_t images = 0;
    restart(line, fake);
    for (int ms = 0; ms < 30000; ms++) {
        jacdacSleep(1);
        if (!pixels(fake).empty()) {
            images++;
            restart(line, fake);
        }
    }
    TEST_ASSERT_EQUAL_UINT(JACDAC_REPLAY_ROW, images);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    TEST_ASSERT_EQUAL_INT(8, r.numPixels());  // a call of the object: written, and counted anew
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
    restart(line, fake);
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT(1, pixels(fake).size());
}

// -- an object that left its ring

// The object went to another ring: the first one, plugged back, is not its ring any more.
static void test_a_ring_left_by_its_object_gets_nothing_when_it_comes_back() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = ring();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    line.unplug(fake);
    jacdacSleep(2500);
    FakeJacdacDevice other = ring("aaaaaaaaaaaaaaaa");
    line.plug(other);
    fake.silent = true;  // only what the other one answers
    other.silent = true;
    r.numPixels();  // the object takes the other ring, which does not answer yet
    fake.silent = false;
    other.silent = false;
    fake.writes.clear();
    line.plug(fake);
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
}

/// A ring class with a choose(), as the buttons have: to give the module back.
struct ChoosableRing : JacdacRgbRing {
    bool choose(uint32_t timeoutMs) { return chooseByGesture("choose", timeoutMs); }
};

// choose() again on a live object gives its ring back: nothing of that object is written to it
// any more, settings included, and its image is not kept for another ring.
static void test_an_object_that_chooses_again_leaves_nothing_to_the_background() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    ChoosableRing r;
    r.fill(0, 0, 255);
    TEST_ASSERT_FALSE(r.choose(50));  // a ring has no gesture: it times out
    restart(line, fake);
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
}

// And when it shows a new image itself, that one is kept.
static void test_an_object_that_shows_again_after_another_one_is_the_one_replayed() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing a;
    JacdacRgbRing b;
    a.fill(255, 0, 0);
    b.fill(0, 0, 255);
    a.fill(0, 255, 0);
    restart(line, fake);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({0, 255, 0}, 8))}));
}

// A ring that does not tell its number of LEDs is still written its brightness when asked.
static void test_brightness_is_written_to_a_ring_that_does_not_tell_its_size() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake("943aa9036cc36b98", {LED});
    line.plug(fake);
    JacdacRgbRing r;
    r.setBrightness(50);
    TEST_ASSERT_TRUE(wrote(fake, 0x01, {128}));
    fake.writes.clear();
    jacdacSleep(3000);  // and the background has nothing to write: the ring was never set up
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
}

// The ring was away when the budget was shared again, then a call of its object gets no
// answer: still nothing in the background, the cap of that moment is not its share.
static void test_a_ring_back_after_a_new_share_stays_out_after_a_call_without_answer() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice first = ring("1111111111111111");
    FakeJacdacDevice second = ring("2222222222222222");
    line.plug(first);
    line.plug(second);
    JacdacRgbRing a(0);
    JacdacRgbRing b(1);
    a.fill(0, 0, 255);
    b.fill(255, 0, 0);
    line.unplug(second);
    jacdacSleep(2500);
    a.fill(0, 255, 0);
    second.writes.clear();
    second.silent = true;
    line.plug(second);
    jacdacSleep(600);
    b.numPixels();  // no answer
    second.silent = false;
    jacdacSleep(3000);
    TEST_ASSERT_EQUAL_UINT(0, second.writes.size());
}

// -- what a call wrote without an answer, and the replay of a restart

// The ring restarts and the sketch shows an image before its announce is heard: the call and
// the frames written again in the background are lost. Once the announce is read the image is
// there within a second, not 2 s after those lost frames.
static void test_an_image_asked_before_the_announce_of_a_restart_is_shown_soon_after_it() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    fake.silent = true;  // restarting
    r.fill(255, 0, 0);
    jacdacSleep(300);
    fake.silent = false;
    restart(line, fake);
    int ms = 0;
    for (; ms < 5000 && pixels(fake).empty(); ms++) {
        jacdacSleep(1);
    }
    TEST_ASSERT_LESS_THAN_INT(700, ms);  // the announce is read within 0.5 s, then three steps
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({255, 0, 0}, 8))}));
}

// A replay has sent the brightness and the cap when the sketch shows a new image that is not
// acknowledged: no hole, the whole list with the new image goes a step later.
static void test_an_image_not_acknowledged_during_a_replay_is_shown_soon() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafRing fake = deafRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    for (int ms = 0; ms < 1200 && fake.writes.size() < 2; ms++) {
        jacdacSleep(1);
    }
    TEST_ASSERT_EQUAL_UINT(2, fake.writes.size());
    fake.deaf = 0x02;
    r.fill(255, 0, 0);
    fake.deaf = 0;
    fake.writes.clear();
    jacdacSleep(300);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({255, 0, 0}, 8))}));
    jacdacSleep(5000);  // once
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
}

// -- the budget and a ring that restarted

// A ring restarted and was lit again in the background, its object was not called since. A
// third ring is lit: the restarted one is written its new share at once, by that call.
static void test_a_restarted_ring_gets_its_new_share_when_another_ring_comes() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice first = oldRing("1111111111111111");
    FakeJacdacDevice second = oldRing("2222222222222222");
    line.plug(first);
    line.plug(second);
    JacdacRgbRing a(0);
    JacdacRgbRing b(1);
    a.fill(0, 0, 255);
    b.fill(255, 0, 0);
    restart(line, first);
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(wrote(first, 0x07, {30, 0}));
    first.writes.clear();
    second.writes.clear();
    FakeJacdacDevice third = oldRing("3333333333333333");
    line.plug(third);
    JacdacRgbRing c(2);
    c.fill(0, 255, 0);
    TEST_ASSERT_TRUE(first.writes == (std::vector<Write>{write(0x07, {20, 0})}));
    TEST_ASSERT_TRUE(second.writes == (std::vector<Write>{write(0x07, {20, 0})}));
    TEST_ASSERT_TRUE(wrote(third, 0x07, {20, 0}));
}

// The same before the background wrote to the restarted ring: its new share by the call, and
// the background writes that share too, never the old one.
static void test_a_ring_just_restarted_gets_its_new_share_twice() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice first = oldRing("1111111111111111");
    FakeJacdacDevice second = oldRing("2222222222222222");
    line.plug(first);
    line.plug(second);
    JacdacRgbRing a(0);
    JacdacRgbRing b(1);
    a.fill(0, 0, 255);
    b.fill(255, 0, 0);
    FakeJacdacDevice third = oldRing("3333333333333333");
    line.plug(third);
    restart(line, first);
    JacdacRgbRing c(2);
    c.fill(0, 255, 0);
    TEST_ASSERT_TRUE(first.writes == (std::vector<Write>{write(0x07, {20, 0})}));
    jacdacSleep(1200);
    TEST_ASSERT_TRUE(first.writes == (std::vector<Write>{write(0x07, {20, 0}), write(0x01, {26}),
                                                         write(0x07, {20, 0}),
                                                         write(0x02, repeat({0, 0, 255}, 8))}));
}

// -- an object without a module

// The ring of the object went away and the others took its part: its methods send no frame
// and do not wait.
static void test_an_object_whose_ring_left_the_budget_sends_nothing() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice first = ring("1111111111111111");
    FakeJacdacDevice second = ring("2222222222222222");
    line.plug(first);
    line.plug(second);
    JacdacRgbRing a(0);
    JacdacRgbRing b(1);
    a.fill(0, 0, 255);
    b.fill(255, 0, 0);
    line.unplug(second);
    jacdacSleep(2500);
    a.fill(0, 255, 0);  // the budget is shared without the second ring
    jacdacSleep(600);   // past the announce of the board
    const size_t sent = line.sent.size();
    const uint32_t t0 = millis();
    b.setBrightness(5);
    b.fill(0, 255, 0);
    b.setPixel(0, 1, 2, 3);
    b.show();
    b.clear();
    TEST_ASSERT_EQUAL_INT(0, b.numPixels());
    TEST_ASSERT_FALSE(b.isConnected());
    TEST_ASSERT_EQUAL_UINT(sent, line.sent.size());
    TEST_ASSERT_LESS_THAN_UINT32(5, millis() - t0);
}

// -- the count of replays in a row, the brightness of two objects, the 2 s after a write again

// A ring that acknowledges its settings and never its image, and a sketch that keeps calling:
// the settings acknowledged at each call do not start the count again. Three times in a row at
// most, as for a ring that acknowledges nothing; an image acknowledged starts it again.
static void test_settings_acknowledged_without_the_image_do_not_start_the_count_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafRing fake = deafRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.numPixels();
    fake.deaf = 0x02;
    size_t background = 0;  // brightness writes that no call made: one per write again
    for (int k = 0; k < 10; k++) {
        r.fill(0, 0, static_cast<float>(k));
        fake.writes.clear();
        jacdacSleep(300);
        background += static_cast<size_t>(
            std::count(fake.writes.begin(), fake.writes.end(), write(0x01, {26})));
    }
    TEST_ASSERT_EQUAL_UINT(JACDAC_REPLAY_ROW, background);
    fake.deaf = 0;
    r.fill(0, 0, 255);  // all acknowledged: counted anew
    fake.deaf = 0x02;
    r.fill(255, 0, 0);
    fake.deaf = 0;
    fake.writes.clear();
    jacdacSleep(300);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {26}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({255, 0, 0}, 8))}));
}

// The same with show(): the settings it writes first do not start the count again either.
static void test_settings_acknowledged_before_show_do_not_start_the_count_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafRing fake = deafRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.numPixels();
    fake.deaf = 0x02;
    size_t background = 0;
    for (int k = 0; k < 10; k++) {
        r.show();
        fake.writes.clear();
        jacdacSleep(300);
        background += static_cast<size_t>(
            std::count(fake.writes.begin(), fake.writes.end(), write(0x01, {26})));
    }
    TEST_ASSERT_EQUAL_UINT(JACDAC_REPLAY_ROW, background);
}

// The first object changed the brightness after the second one showed its image. After a
// restart the call of the second object writes that brightness, not the older one of its own,
// and the next replay keeps it.
static void test_the_object_that_holds_the_image_writes_the_brightness_asked_last() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing a;
    JacdacRgbRing b;
    a.fill(255, 0, 0);
    b.fill(0, 0, 255);
    a.setBrightness(50);
    const std::vector<Write> blue = {write(0x01, {128}), write(0x07, {60, 0}),
                                     write(0x02, repeat({0, 0, 255}, 8))};
    restart(line, fake);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(fake.writes == blue);
    fake.writes.clear();
    TEST_ASSERT_EQUAL_INT(8, b.numPixels());
    TEST_ASSERT_TRUE(fake.writes == blue);
    restart(line, fake);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(fake.writes == blue);
    fake.writes.clear();
    b.setBrightness(100);  // and its own, asked after, is the last one again
    restart(line, fake);
    Jacdac.poll();
    TEST_ASSERT_EQUAL_INT(8, a.numPixels());
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {255}), write(0x07, {60, 0})}));
}

// The replay of a restart ends, then an image is not acknowledged: written again a step later.
// That does not shorten the 2 s of the replay: a restart seen after it is replayed no earlier
// than 2 s after the last frame replayed for the first restart.
static void test_an_image_written_again_does_not_shorten_the_2_s_of_a_replay() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafRing fake = deafRing();
    line.plug(fake);
    JacdacRgbRing r;
    r.fill(0, 0, 255);
    restart(line, fake);
    for (int ms = 0; ms < 1200 && fake.writes.size() < 3; ms++) {
        jacdacSleep(1);
    }
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    const uint32_t replayed = millisClock();
    fake.deaf = 0x02;
    r.fill(255, 0, 0);
    fake.deaf = 0;
    fake.writes.clear();
    jacdacSleep(300);
    const std::vector<Write> red = {write(0x01, {26}), write(0x07, {60, 0}),
                                    write(0x02, repeat({255, 0, 0}, 8))};
    TEST_ASSERT_TRUE(fake.writes == red);  // long before the 2 s
    TEST_ASSERT_LESS_THAN_UINT32(1000, millisClock() - replayed);
    restart(line, fake);
    for (int ms = 0; ms < 5000 && fake.writes.empty(); ms++) {
        jacdacSleep(1);
    }
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(JACDAC_REPLAY_APART_MS, millisClock() - replayed);
    TEST_ASSERT_LESS_THAN_UINT32(JACDAC_REPLAY_APART_MS + 100, millisClock() - replayed);
    jacdacSleep(300);
    TEST_ASSERT_TRUE(fake.writes == red);
}

// A second object made late, on a ring another object lit: its first call, one that only
// configures, does not take the ring over. It writes the brightness asked last for that ring,
// not its own default, and the image of the first object stays the one written again.
static void test_a_late_second_object_does_not_take_the_ring_over() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing a;
    a.setBrightness(80);
    a.fill(255, 0, 0);
    const std::vector<Write> settings = {write(0x01, {204}), write(0x07, {60, 0})};
    const std::vector<Write> red = {write(0x01, {204}), write(0x07, {60, 0}),
                                    write(0x02, repeat({255, 0, 0}, 8))};
    JacdacRgbRing b;
    fake.writes.clear();
    TEST_ASSERT_EQUAL_INT(8, b.numPixels());
    TEST_ASSERT_TRUE(fake.writes == settings);
    restart(line, fake);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(fake.writes == red);
    restart(line, fake);
    Jacdac.poll();
    TEST_ASSERT_EQUAL_INT(8, b.numPixels());  // after a restart too
    TEST_ASSERT_TRUE(fake.writes == settings);
    fake.writes.clear();
    TEST_ASSERT_EQUAL_INT(8, a.numPixels());  // the first object still writes its image
    TEST_ASSERT_TRUE(fake.writes == red);
}

// The same when that first call gives a brightness: it is the one asked last, written with the
// image of the first object.
static void test_a_brightness_from_a_late_second_object_keeps_the_image_shown() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing a;
    a.setBrightness(80);
    a.fill(255, 0, 0);
    JacdacRgbRing b;
    fake.writes.clear();
    b.setBrightness(50);
    TEST_ASSERT_FALSE(wrote(fake, 0x01, {26}));
    TEST_ASSERT_EQUAL_UINT(0, pixels(fake).size());
    TEST_ASSERT_TRUE(fake.writes.back() == write(0x01, {128}));
    const std::vector<Write> red = {write(0x01, {128}), write(0x07, {60, 0}),
                                    write(0x02, repeat({255, 0, 0}, 8))};
    restart(line, fake);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(fake.writes == red);
    restart(line, fake);
    Jacdac.poll();
    TEST_ASSERT_EQUAL_INT(8, a.numPixels());
    TEST_ASSERT_TRUE(fake.writes == red);
}

// That brightness is not acknowledged: the background writes the whole list again, with the
// image of the first object.
static void test_an_unacked_brightness_from_a_late_second_object_is_written_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    DeafRing fake = deafRing();
    line.plug(fake);
    JacdacRgbRing a;
    a.fill(255, 0, 0);
    JacdacRgbRing b;
    TEST_ASSERT_EQUAL_INT(8, b.numPixels());
    fake.deaf = 0x01;
    b.setBrightness(50);
    fake.deaf = 0;
    fake.writes.clear();
    jacdacSleep(300);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Write>{write(0x01, {128}), write(0x07, {60, 0}),
                                                        write(0x02, repeat({255, 0, 0}, 8))}));
}

// Only an image displaces the image of the other object: the late one shows its own.
static void test_a_late_second_object_that_shows_an_image_is_the_one_replayed() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    JacdacRgbRing a;
    a.setBrightness(80);
    a.fill(255, 0, 0);
    JacdacRgbRing b;
    b.fill(0, 0, 255);
    const std::vector<Write> blue = {write(0x01, {204}), write(0x07, {60, 0}),
                                     write(0x02, repeat({0, 0, 255}, 8))};
    restart(line, fake);
    jacdacSleep(3000);
    TEST_ASSERT_TRUE(fake.writes == blue);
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
    RUN_TEST(test_a_ring_back_as_a_servo_keeps_the_angle_in_the_background);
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
    RUN_TEST(test_a_restart_shows_the_image_again_without_a_call);
    RUN_TEST(test_the_background_shows_what_was_shown_not_the_buffer);
    RUN_TEST(test_the_background_shows_nothing_before_a_first_image);
    RUN_TEST(test_the_background_writes_nothing_once_the_object_is_gone);
    RUN_TEST(test_the_background_caps_the_current_at_the_present_share);
    RUN_TEST(test_a_new_image_after_a_restart_is_not_followed_by_the_old_one);
    RUN_TEST(test_a_call_in_the_middle_of_a_replay_takes_over);
    RUN_TEST(test_the_background_forgets_an_image_replaced_without_the_module);
    RUN_TEST(test_a_ring_plugged_back_shows_its_image_without_a_call);
    RUN_TEST(test_a_replacement_ring_waits_for_a_call);
    RUN_TEST(test_the_next_call_after_a_background_replay_writes_it_all_again);
    RUN_TEST(test_the_background_stays_out_of_a_method);
    RUN_TEST(test_a_call_without_an_answer_leaves_the_background_its_writes);
    RUN_TEST(test_a_cap_not_acknowledged_is_written_in_the_background_before_the_pixels);
    RUN_TEST(test_an_image_not_acknowledged_is_shown_in_the_background);
    RUN_TEST(test_a_call_that_wrote_it_all_leaves_nothing_to_the_background);
    RUN_TEST(test_a_cap_lost_in_the_background_is_written_at_the_next_call);
    RUN_TEST(test_the_background_writes_a_brightness_changed_without_the_ring);
    RUN_TEST(test_the_background_forgets_an_image_replaced_by_show_without_the_module);
    RUN_TEST(test_two_objects_of_one_ring_are_replayed_once_with_the_last_image);
    RUN_TEST(test_a_brightness_from_a_displaced_object_keeps_the_image_shown);
    RUN_TEST(test_an_unacked_brightness_from_a_displaced_object_is_written_again);
    RUN_TEST(test_a_displaced_object_called_after_a_restart_writes_the_last_brightness);
    RUN_TEST(test_a_displaced_object_left_alone_keeps_the_settings);
    RUN_TEST(test_a_displaced_object_left_alone_does_not_show_its_old_image);
    RUN_TEST(test_an_object_that_takes_a_ring_back_replays_its_last_brightness);
    RUN_TEST(test_a_ring_back_after_the_budget_was_shared_without_it_waits_for_a_call);
    RUN_TEST(test_a_ring_back_while_the_budget_is_still_shared_is_replayed);
    RUN_TEST(test_a_ring_that_restarts_twice_in_a_row_is_lit_again);
    RUN_TEST(test_no_pixels_without_the_cap_whenever_the_ring_restarts);
    RUN_TEST(test_a_ring_that_keeps_restarting_is_replayed_three_times);
    RUN_TEST(test_a_ring_left_by_its_object_gets_nothing_when_it_comes_back);
    RUN_TEST(test_an_object_that_chooses_again_leaves_nothing_to_the_background);
    RUN_TEST(test_an_object_that_shows_again_after_another_one_is_the_one_replayed);
    RUN_TEST(test_brightness_is_written_to_a_ring_that_does_not_tell_its_size);
    RUN_TEST(test_a_ring_back_after_a_new_share_stays_out_after_a_call_without_answer);
    RUN_TEST(test_an_image_asked_before_the_announce_of_a_restart_is_shown_soon_after_it);
    RUN_TEST(test_an_image_not_acknowledged_during_a_replay_is_shown_soon);
    RUN_TEST(test_a_restarted_ring_gets_its_new_share_when_another_ring_comes);
    RUN_TEST(test_a_ring_just_restarted_gets_its_new_share_twice);
    RUN_TEST(test_an_object_whose_ring_left_the_budget_sends_nothing);
    RUN_TEST(test_settings_acknowledged_without_the_image_do_not_start_the_count_again);
    RUN_TEST(test_settings_acknowledged_before_show_do_not_start_the_count_again);
    RUN_TEST(test_the_object_that_holds_the_image_writes_the_brightness_asked_last);
    RUN_TEST(test_an_image_written_again_does_not_shorten_the_2_s_of_a_replay);
    RUN_TEST(test_a_late_second_object_does_not_take_the_ring_over);
    RUN_TEST(test_a_brightness_from_a_late_second_object_keeps_the_image_shown);
    RUN_TEST(test_an_unacked_brightness_from_a_late_second_object_is_written_again);
    RUN_TEST(test_a_late_second_object_that_shows_an_image_is_the_one_replayed);
    return UNITY_END();
}
