// SPDX-License-Identifier: GPL-3.0-or-later
// Line Sensor of the Climate Action Kit: three reflected light services in one module. No module
// was at hand: the fakes follow the Jacdac specification.

#include <math.h>
#include <unity.h>

#include "JacdacLineSensor.h"
#include "jacdac_test_bus.h"

constexpr uint32_t REFLECTED = 0x126C4CB2;

static const Bytes NOTHING = {0x00, 0x00}, BELOW_HALF = {0xFF, 0x7F}, HALF = {0x00, 0x80},
                   FULL = {0xFF, 0xFF};

template <typename Device = FakeJacdacDevice>
static Device sensor(const std::vector<Bytes>& raws, const char* id = "d1b2c3d4e5f60718") {
    Device d(id, std::vector<uint32_t>(raws.size(), REFLECTED));
    for (size_t i = 0; i < raws.size(); i++) {
        d.reg(0x101, raws[i], static_cast<uint8_t>(i + 1));
    }
    return d;
}

static void assertSpots(float one, float two, float three, const JacdacLineSpots& got) {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, one, got.spot1);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, two, got.spot2);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, three, got.spot3);
}

static void assertNoSpot(const JacdacLineSpots& got) {
    TEST_ASSERT_TRUE(isnan(got.spot1));
    TEST_ASSERT_TRUE(isnan(got.spot2));
    TEST_ASSERT_TRUE(isnan(got.spot3));
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_read_gives_the_three_spots_in_order() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({NOTHING, HALF, FULL});
    line.plug(fake);
    assertSpots(0, 50, 100, JacdacLineSensor().read());
}

// A get reuses a reply younger than 50 ms: read() then isBright() ask each spot once.
static void test_read_asks_each_spot_once() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({BELOW_HALF, HALF, FULL});
    line.plug(fake);
    JacdacLineSensor s;
    s.read();   // a sensor woken up is asked its first reading with the frame of a get
    delay(60);  // past the reply kept by get
    const size_t before = line.gets(0x101);
    assertSpots(49.999f, 50.001f, 100, s.read());
    TEST_ASSERT_FALSE(s.isBright(1));
    TEST_ASSERT_TRUE(s.isBright(2));
    TEST_ASSERT_TRUE(s.isBright(3));
    TEST_ASSERT_EQUAL_UINT(before + 3, line.gets(0x101));
}

static void test_is_bright_from_half() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({BELOW_HALF, HALF, FULL});
    line.plug(fake);
    JacdacLineSensor s;
    TEST_ASSERT_FALSE(s.isBright(1));
    TEST_ASSERT_TRUE(s.isBright(2));
    TEST_ASSERT_TRUE(s.isBright(3));
}

static void test_an_unknown_spot_is_not_bright() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({FULL, FULL, FULL});
    line.plug(fake);
    JacdacLineSensor s;
    for (int spot : {-1, 0, 4, 257}) {
        TEST_ASSERT_FALSE(s.isBright(spot));
    }
}

static void test_missing_module() {
    FakeJacdacLine line;
    jacdacFresh(line);
    JacdacLineSensor s;
    assertNoSpot(s.read());
    TEST_ASSERT_FALSE(s.isBright(1));
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Line sensor: not on the Jacdac bus (J01)\n",
                             jacdacLogged().c_str());
}

static void test_a_spot_without_answer_is_nan() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({FULL, {0xFF}, NOTHING});
    line.plug(fake);
    const JacdacLineSpots got = JacdacLineSensor().read();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100, got.spot1);
    TEST_ASSERT_TRUE(isnan(got.spot2));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0, got.spot3);
}

// The spots a module lacks must not repeat the first one.
static void test_a_module_with_one_spot() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({FULL});
    line.plug(fake);
    JacdacLineSensor s;
    const JacdacLineSpots got = s.read();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100, got.spot1);
    TEST_ASSERT_TRUE(isnan(got.spot2));
    TEST_ASSERT_TRUE(isnan(got.spot3));
    TEST_ASSERT_FALSE(s.isBright(3));
}

static void test_the_three_services_are_woken() {
    FakeJacdacLine line;
    jacdacFresh(line);
    ReferenceJacdacSensor fake = sensor<ReferenceJacdacSensor>({FULL, HALF, FULL});
    fake.stale = NOTHING;
    line.plug(fake);
    assertSpots(100, 50, 100, JacdacLineSensor().read());
    using Write = std::tuple<uint8_t, uint16_t, Bytes>;
    TEST_ASSERT_TRUE(fake.writes ==
                     (std::vector<Write>{{1, 0x001, {1}}, {2, 0x001, {1}}, {3, 0x001, {1}}}));
}

static void test_restarted_module_is_woken_again() {
    FakeJacdacLine line;
    jacdacFresh(line);
    ReferenceJacdacSensor fake = sensor<ReferenceJacdacSensor>({FULL, NOTHING, HALF});
    fake.stale = NOTHING;
    fake.restarts = 5;
    line.plug(fake);
    JacdacLineSensor s;
    assertSpots(100, 0, 50, s.read());
    fake.restart();
    line.inject(fake.announce());
    assertSpots(100, 0, 50, s.read());
}

static void test_unplugged_then_plugged_back() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = sensor({FULL, NOTHING, FULL});
    line.plug(fake);
    JacdacLineSensor s;
    assertSpots(100, 0, 100, s.read());
    line.unplug(fake);
    delay(2500);
    assertNoSpot(s.read());
    line.plug(fake);
    assertSpots(100, 0, 100, s.read());
}

static void test_replaced_by_a_module_with_fewer_spots() {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice three = sensor({FULL, FULL, FULL});
    FakeJacdacDevice one = sensor({HALF}, "e1b2c3d4e5f60718");
    line.plug(three);
    JacdacLineSensor s;
    assertSpots(100, 100, 100, s.read());
    line.unplug(three);
    delay(2500);
    line.plug(one);
    const JacdacLineSpots got = s.read();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50, got.spot1);
    TEST_ASSERT_TRUE(isnan(got.spot2));
    TEST_ASSERT_TRUE(isnan(got.spot3));
}

// Issue #763: a sensor that sleeps again answers 0, which is no dark surface.
static void test_zeros_of_a_restarted_sensor_are_no_measure() {
    FakeJacdacLine line;
    jacdacFresh(line);
    SleepingJacdacSensor fake = sensor<SleepingJacdacSensor>({FULL, FULL, FULL});
    fake.stale = NOTHING;
    line.plug(fake);
    JacdacLineSensor s;
    assertSpots(100, 100, 100, s.read());
    delay(60);
    fake.restart();
    assertSpots(100, 100, 100, s.read());
    delay(60);
    fake.restart();
    TEST_ASSERT_TRUE(s.isBright(2));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_read_gives_the_three_spots_in_order);
    RUN_TEST(test_read_asks_each_spot_once);
    RUN_TEST(test_is_bright_from_half);
    RUN_TEST(test_an_unknown_spot_is_not_bright);
    RUN_TEST(test_missing_module);
    RUN_TEST(test_a_spot_without_answer_is_nan);
    RUN_TEST(test_a_module_with_one_spot);
    RUN_TEST(test_the_three_services_are_woken);
    RUN_TEST(test_restarted_module_is_woken_again);
    RUN_TEST(test_unplugged_then_plugged_back);
    RUN_TEST(test_replaced_by_a_module_with_fewer_spots);
    RUN_TEST(test_zeros_of_a_restarted_sensor_are_no_measure);
    return UNITY_END();
}
