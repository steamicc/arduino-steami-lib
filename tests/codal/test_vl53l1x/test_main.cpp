// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the VL53L1X: the bus and the events. The driver itself is tested in
// tests/native/test_vl53l1x, and what every sensor shares (SteamiSampler) in test_bme280.

#include <SteamiEvents.h>
#include <SteamiVL53L1X.h>
#include <unity.h>

#include <memory>

#include "steami_fake_chips.h"

using codal::EventModel;
using codal::fakeTimer;

static codal::STM32I2C i2c;
static EventModel bus;
static std::unique_ptr<SteamiVL53L1X> sensor;

void setUp() {
    sensor.reset();
    fakeTimer = codal::FakeTimer();
    bus = EventModel();
    EventModel::defaultEventBus = &bus;
    i2c = codal::STM32I2C();
    steamiFakeVl53l1x(i2c);
    sensor = std::make_unique<SteamiVL53L1X>(i2c);
}
void tearDown() {
    sensor.reset();
}

// begin() resets the registers: the measure comes after.
static void begin_with(uint16_t mm) {
    TEST_ASSERT_TRUE(sensor->begin());
    steamiFakeVl53l1xDistance(i2c, mm);
}

void test_reads_the_distance() {
    begin_with(500);
    TEST_ASSERT_EQUAL(500, sensor->distanceMm());
    TEST_ASSERT_EQUAL(RANGE_STATUS_VALID, sensor->rangeStatus());
}

void test_an_absent_chip() {
    i2c.remove(VL53L1X_I2C_DEFAULT_ADDR);
    TEST_ASSERT_FALSE(sensor->begin());
    TEST_ASSERT_EQUAL(0, sensor->distanceMm());
    TEST_ASSERT_EQUAL(RANGE_STATUS_UNKNOWN, sensor->rangeStatus());
}

// The settings are 91 bytes, in frames of 32 at most.
void test_the_frames_on_the_bus() {
    TEST_ASSERT_TRUE(sensor->begin());
    size_t longest = 0;
    for (const auto& frame : i2c.frames) {
        TEST_ASSERT_EQUAL(VL53L1X_I2C_DEFAULT_ADDR << 1, frame.address);
        longest = frame.bytes.size() > longest ? frame.bytes.size() : longest;
    }
    TEST_ASSERT_EQUAL(32, longest);
}

void test_sends_an_event_per_measure() {
    begin_with(1234);
    TEST_ASSERT_EQUAL(DEVICE_OK, sensor->startEvents(100));
    TEST_ASSERT_EQUAL(RANGE_STATUS_UNKNOWN, sensor->last().rangeStatus);
    codal::fiber_sleep(350);
    TEST_ASSERT_EQUAL(3, bus.count(DEVICE_ID_DISTANCE));
    TEST_ASSERT_EQUAL(STEAMI_EVT_DATA_UPDATE, bus.sent.back().value);
    TEST_ASSERT_EQUAL(1234, sensor->last().distanceMm);
    TEST_ASSERT_EQUAL(RANGE_STATUS_VALID, sensor->last().rangeStatus);
}

void test_no_target_is_a_measure() {
    begin_with(500);
    sensor->startEvents(100);
    codal::fiber_sleep(150);
    steamiFakeVl53l1xRawRangeStatus(i2c, 4);  // the signal is too weak
    codal::fiber_sleep(100);
    TEST_ASSERT_EQUAL(2, bus.count(DEVICE_ID_DISTANCE));
    TEST_ASSERT_EQUAL(0, sensor->last().distanceMm);
    TEST_ASSERT_EQUAL(2, sensor->last().rangeStatus);
}

void test_a_failed_measure_sends_nothing_and_keeps_the_last_one() {
    begin_with(500);
    sensor->startEvents(100);
    codal::fiber_sleep(150);
    i2c.failReads = true;
    codal::fiber_sleep(3000);
    TEST_ASSERT_EQUAL(1, bus.count(DEVICE_ID_DISTANCE));
    TEST_ASSERT_EQUAL(500, sensor->last().distanceMm);
    TEST_ASSERT_EQUAL(RANGE_STATUS_VALID, sensor->last().rangeStatus);
    i2c.failReads = false;
    codal::fiber_sleep(1500);
    TEST_ASSERT_GREATER_THAN(1, bus.count(DEVICE_ID_DISTANCE));
}

void test_sends_events_after_set_fast() {
    TEST_ASSERT_TRUE(sensor->begin());
    TEST_ASSERT_TRUE(sensor->setFast());
    steamiFakeVl53l1xDistance(i2c, 300);
    sensor->startEvents(40);
    codal::fiber_sleep(210);
    TEST_ASSERT_EQUAL(5, bus.count(DEVICE_ID_DISTANCE));
    TEST_ASSERT_EQUAL(300, sensor->last().distanceMm);
}

// No measure is ready: the driver waits for it.
void test_stopped_during_a_measure() {
    struct Stopper {
        void stop(codal::Event) {
            sensor->stopEvents();
            steamiFakeVl53l1xDataReady(i2c, true);
        }
    } stopper;
    bus.listen(1000, 1, &stopper, &Stopper::stop, 0);
    begin_with(500);
    steamiFakeVl53l1xDataReady(i2c, false);
    sensor->startEvents(100);
    codal::system_timer_event_every(150, 1000, 1);
    codal::fiber_sleep(400);
    TEST_ASSERT_EQUAL(0, bus.count(DEVICE_ID_DISTANCE));
    TEST_ASSERT_EQUAL(RANGE_STATUS_UNKNOWN, sensor->last().rangeStatus);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_reads_the_distance);
    RUN_TEST(test_an_absent_chip);
    RUN_TEST(test_the_frames_on_the_bus);
    RUN_TEST(test_sends_an_event_per_measure);
    RUN_TEST(test_no_target_is_a_measure);
    RUN_TEST(test_a_failed_measure_sends_nothing_and_keeps_the_last_one);
    RUN_TEST(test_sends_events_after_set_fast);
    RUN_TEST(test_stopped_during_a_measure);
    return UNITY_END();
}
