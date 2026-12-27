// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the WSEN-PADS: the bus and the events. The driver itself is tested in
// tests/native/test_wsen_pads, and what every sensor shares (SteamiSampler) in test_bme280.

#include <SteamiEvents.h>
#include <SteamiWsenHids.h>
#include <SteamiWsenPads.h>
#include <unity.h>

#include <memory>

#include "steami_fake_chips.h"

using codal::EventModel;
using codal::fakeTimer;

static codal::STM32I2C i2c;
static EventModel bus;
static std::unique_ptr<SteamiWsenPads> sensor;

void setUp() {
    sensor.reset();
    fakeTimer = codal::FakeTimer();
    bus = EventModel();
    EventModel::defaultEventBus = &bus;
    i2c = codal::STM32I2C();
    steamiFakeWsenPads(i2c, 22.5f, 1013.25f);
    sensor = std::make_unique<SteamiWsenPads>(i2c);
}
void tearDown() {
    sensor.reset();
}

static void check_values(const SteamiWsenPads::ReadResult& r) {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1013.25f, r.pressure);
    TEST_ASSERT_FLOAT_WITHIN(0.011f, 22.5f, r.temperature);
}

void test_reads_the_values() {
    TEST_ASSERT_TRUE(sensor->begin());
    check_values(sensor->read());
}

void test_asks_if_the_chip_is_there_with_an_empty_frame() {
    sensor->begin();
    TEST_ASSERT_EQUAL_HEX16(0xBA, i2c.frames[0].address);
    TEST_ASSERT_EQUAL(0, i2c.frames[0].bytes.size());
}

void test_an_absent_chip() {
    i2c.remove(WSEN_PADS_I2C_DEFAULT_ADDR);
    TEST_ASSERT_FALSE(sensor->begin());
    TEST_ASSERT_TRUE(isnan(sensor->pressureHpa()));
}

// The temperature of a V1a/V1b comes from the WSEN-HIDS.
void test_sends_the_pressure_only() {
    sensor->begin();
    TEST_ASSERT_EQUAL(DEVICE_OK, sensor->startEvents(100));
    TEST_ASSERT_TRUE(isnan(sensor->last().pressure));
    codal::fiber_sleep(350);
    TEST_ASSERT_EQUAL(3, bus.count(DEVICE_ID_PRESSURE));
    TEST_ASSERT_EQUAL(0, bus.count(DEVICE_ID_THERMOMETER));
    TEST_ASSERT_EQUAL(STEAMI_EVT_DATA_UPDATE, bus.sent.back().value);
    check_values(sensor->last());
}

void test_a_failed_measure_sends_nothing_and_keeps_the_last_one() {
    sensor->begin();
    sensor->startEvents(100);
    codal::fiber_sleep(150);
    i2c.failReads = true;
    codal::fiber_sleep(500);
    TEST_ASSERT_EQUAL(1, bus.count(DEVICE_ID_PRESSURE));
    check_values(sensor->last());
    i2c.failReads = false;
    codal::fiber_sleep(300);
    TEST_ASSERT_GREATER_THAN(1, bus.count(DEVICE_ID_PRESSURE));
}

// The two sensors of a V1a/V1b, on the same bus and at different periods.
void test_goes_with_the_wsen_hids() {
    steamiFakeWsenHids(i2c, 21.5f, 48.0f);
    SteamiWsenHids hids(i2c);
    TEST_ASSERT_TRUE(hids.begin());
    TEST_ASSERT_TRUE(sensor->begin());
    hids.startEvents(100);
    sensor->startEvents(50);
    codal::fiber_sleep(420);
    TEST_ASSERT_EQUAL(4, bus.count(DEVICE_ID_THERMOMETER));
    TEST_ASSERT_EQUAL(8, bus.count(DEVICE_ID_PRESSURE));
    hids.stopEvents();
    codal::fiber_sleep(100);
    TEST_ASSERT_EQUAL(4, bus.count(DEVICE_ID_THERMOMETER));
    TEST_ASSERT_EQUAL(10, bus.count(DEVICE_ID_PRESSURE));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_reads_the_values);
    RUN_TEST(test_asks_if_the_chip_is_there_with_an_empty_frame);
    RUN_TEST(test_an_absent_chip);
    RUN_TEST(test_sends_the_pressure_only);
    RUN_TEST(test_a_failed_measure_sends_nothing_and_keeps_the_last_one);
    RUN_TEST(test_goes_with_the_wsen_hids);
    return UNITY_END();
}
