// SPDX-License-Identifier: GPL-3.0-or-later
// The readings of the bench tests of the Climate Action Kit (tests/hardware/test_jacdac), on fake
// modules: a KittenBot module with the same service must neither fail nor pass them.

#include <math.h>
#include <unity.h>

#include "../../hardware/test_jacdac/climate_kit.h"
#include "JacdacMoistureSensor.h"
#include "JacdacSolarSensor.h"
#include "JacdacSonarSensor.h"
#include "jacdac_test_bus.h"

struct Kind {
    BenchReading (*read)();
    uint32_t service;
    uint32_t product;
    uint32_t other;  // a module with the same service
    Bytes half;      // 50 % or 50 cm
};

static const Kind MOISTURE = {benchMoisture, 0x1D4AA3B3, 870361737, 1, {0x00, 0x80}};
static const Kind SOLAR = {benchSolar, 0x17DC9A1C, 1005257879, 1017391393, {0x00, 0x80}};
static const Kind SONAR = {benchSonar, 0x141A6B8A, 926591985, 983895657, {0x00, 0x80, 0, 0}};
static const Kind PH = {benchPh, 0x1E9778C5, 931094303, 1, {0x00, 0x70}};  // half: pH 7
static const Kind* const KINDS[] = {&MOISTURE, &SOLAR, &SONAR};

static FakeJacdacDevice module(const Kind& kind, const char* id, uint32_t product, Bytes raw) {
    FakeJacdacDevice d(id, {kind.service});
    d.product(product).reg(0x101, std::move(raw));
    return d;
}

static BenchReading readAlone(const Kind& kind, Bytes raw) {
    FakeJacdacLine line;
    jacdacFresh(line);
    FakeJacdacDevice fake = module(kind, "a1b2c3d4e5f60718", kind.product, std::move(raw));
    line.plug(fake);
    return kind.read();
}

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static void test_an_empty_bench_has_no_module() {
    for (const Kind* kind : KINDS) {
        FakeJacdacLine line;
        jacdacFresh(line);
        TEST_ASSERT_FALSE(kind->read().present);
    }
}

static void test_another_module_of_the_same_service_is_not_the_one() {
    for (const Kind* kind : KINDS) {
        FakeJacdacLine line;
        jacdacFresh(line);
        FakeJacdacDevice other = module(*kind, "a1b2c3d4e5f60718", kind->other, kind->half);
        line.plug(other);
        TEST_ASSERT_FALSE(kind->read().present);
    }
}

static void test_the_module_of_the_kit_is_found_after_others() {
    for (const Kind* kind : KINDS) {
        FakeJacdacLine line;
        jacdacFresh(line);
        FakeJacdacDevice first = module(*kind, "0000000000000001", kind->other, {});
        FakeJacdacDevice second = module(*kind, "0000000000000002", kind->other, {});
        FakeJacdacDevice ours = module(*kind, "0000000000000003", kind->product, kind->half);
        line.plug(first);
        line.plug(second);
        line.plug(ours);
        line.announceAll();
        const BenchReading r = kind->read();
        TEST_ASSERT_TRUE(r.present);
        TEST_ASSERT_TRUE(r.plausible);
        TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, r.value);
    }
}

// The reference firmware sends a 0 before its first measure. Dry air is a true 0 for Moisture.
static void test_a_zero_is_refused_where_the_bench_cannot_give_one() {
    TEST_ASSERT_TRUE(readAlone(MOISTURE, {0, 0}).plausible);
    TEST_ASSERT_FALSE(readAlone(SOLAR, {0, 0}).plausible);
    TEST_ASSERT_FALSE(readAlone(SONAR, {0, 0, 0, 0}).plausible);
}

static void test_a_present_module_without_a_reading_fails() {
    for (const Kind* kind : KINDS) {
        const BenchReading r = readAlone(*kind, {});
        TEST_ASSERT_TRUE(r.present);
        TEST_ASSERT_TRUE(isnan(r.value));
        TEST_ASSERT_FALSE(r.plausible);
    }
}

static void test_a_distance_out_of_reach_is_refused() {
    TEST_ASSERT_FALSE(readAlone(SONAR, {0xFF, 0xFF, 0xFF, 0xFF}).plausible);
}

static void test_a_ph_is_on_its_scale() {
    const BenchReading r = readAlone(PH, PH.half);
    TEST_ASSERT_TRUE(r.plausible);
    TEST_ASSERT_EQUAL_FLOAT(7.0f, r.value);
    TEST_ASSERT_FALSE(readAlone(PH, {0xFF, 0xFF}).plausible);
    TEST_ASSERT_TRUE(readAlone(PH, {}).present);
    TEST_ASSERT_FALSE(readAlone(PH, {}).plausible);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_an_empty_bench_has_no_module);
    RUN_TEST(test_another_module_of_the_same_service_is_not_the_one);
    RUN_TEST(test_the_module_of_the_kit_is_found_after_others);
    RUN_TEST(test_a_zero_is_refused_where_the_bench_cannot_give_one);
    RUN_TEST(test_a_present_module_without_a_reading_fails);
    RUN_TEST(test_a_distance_out_of_reach_is_refused);
    RUN_TEST(test_a_ph_is_on_its_scale);
    return UNITY_END();
}
