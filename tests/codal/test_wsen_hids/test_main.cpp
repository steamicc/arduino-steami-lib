// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the WSEN-HIDS: the bus and the events. The driver itself is tested in
// tests/native/test_wsen_hids, and what every sensor shares (SteamiSampler) in test_bme280.

#include <SteamiEvents.h>
#include <SteamiWsenHids.h>
#include <unity.h>

#include <memory>

#include "steami_fake_chips.h"

using codal::EventModel;
using codal::fakeTimer;

static codal::STM32I2C i2c;
static EventModel bus;
static std::unique_ptr<SteamiWsenHids> sensor;

void setUp() {
    sensor.reset();
    fakeTimer = codal::FakeTimer();
    bus = EventModel();
    EventModel::defaultEventBus = &bus;
    i2c = codal::STM32I2C();
    steamiFakeWsenHids(i2c, 21.5f, 48.0f);
    sensor = std::make_unique<SteamiWsenHids>(i2c);
}
void tearDown() {
    sensor.reset();
}

static void check_values(const SteamiWsenHids::ReadResult& r) {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 21.5f, r.temperature);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 48.0f, r.humidity);
}

void test_reads_the_values() {
    TEST_ASSERT_TRUE(sensor->begin());
    check_values(sensor->read());
}

void test_a_burst_asks_for_the_auto_increment() {
    sensor->begin();
    sensor->setContinuous(WSEN_HIDS_ODR_1_HZ);
    i2c.frames.clear();
    sensor->read();
    const auto& last = i2c.frames.back();
    TEST_ASSERT_EQUAL_HEX16(0xBE, last.address);
    TEST_ASSERT_EQUAL(1, last.bytes.size());
    TEST_ASSERT_EQUAL_HEX8(WSEN_HIDS_REG_TEMP_OUT_L | 0x80, last.bytes[0]);
    TEST_ASSERT_TRUE(last.repeated);
}

void test_an_absent_chip() {
    i2c.remove(WSEN_HIDS_DEFAULT_ADDRESS);
    TEST_ASSERT_FALSE(sensor->begin());
    TEST_ASSERT_TRUE(isnan(sensor->temperature()));
}

void test_sends_the_temperature_and_the_humidity() {
    sensor->begin();
    TEST_ASSERT_EQUAL(DEVICE_OK, sensor->startEvents(100));
    TEST_ASSERT_TRUE(isnan(sensor->last().temperature));
    codal::fiber_sleep(350);
    TEST_ASSERT_EQUAL(3, bus.count(DEVICE_ID_THERMOMETER));
    TEST_ASSERT_EQUAL(3, bus.count(DEVICE_ID_HUMIDITY));
    TEST_ASSERT_EQUAL(0, bus.count(DEVICE_ID_PRESSURE));
    TEST_ASSERT_EQUAL(STEAMI_EVT_DATA_UPDATE, bus.sent.back().value);
    check_values(sensor->last());
}

void test_a_failed_measure_sends_nothing_and_keeps_the_last_one() {
    sensor->begin();
    sensor->startEvents(100);
    codal::fiber_sleep(150);
    i2c.failReads = true;
    codal::fiber_sleep(500);
    TEST_ASSERT_EQUAL(1, bus.count(DEVICE_ID_THERMOMETER));
    check_values(sensor->last());
    i2c.failReads = false;
    codal::fiber_sleep(300);
    TEST_ASSERT_GREATER_THAN(1, bus.count(DEVICE_ID_THERMOMETER));
}

void test_without_begin_no_event() {
    TEST_ASSERT_EQUAL(DEVICE_OK, sensor->startEvents(100));
    codal::fiber_sleep(500);
    TEST_ASSERT_EQUAL(0, bus.count(DEVICE_ID_THERMOMETER));
}

// No sample yet: read() waits up to 200 ms.
void test_stopped_during_a_measure() {
    i2c.setRegister(WSEN_HIDS_DEFAULT_ADDRESS, WSEN_HIDS_REG_STATUS, 0);
    struct Stopper {
        void stop(codal::Event) {
            sensor->stopEvents();
            i2c.setRegister(WSEN_HIDS_DEFAULT_ADDRESS, WSEN_HIDS_REG_STATUS, 0x03);
        }
    } stopper;
    bus.listen(1000, 1, &stopper, &Stopper::stop, 0);
    sensor->begin();
    sensor->startEvents(100);
    codal::system_timer_event_every(150, 1000, 1);
    codal::fiber_sleep(400);
    TEST_ASSERT_EQUAL(0, bus.count(DEVICE_ID_THERMOMETER));
    TEST_ASSERT_TRUE(isnan(sensor->last().temperature));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_reads_the_values);
    RUN_TEST(test_a_burst_asks_for_the_auto_increment);
    RUN_TEST(test_an_absent_chip);
    RUN_TEST(test_sends_the_temperature_and_the_humidity);
    RUN_TEST(test_a_failed_measure_sends_nothing_and_keeps_the_last_one);
    RUN_TEST(test_without_begin_no_event);
    RUN_TEST(test_stopped_during_a_measure);
    return UNITY_END();
}
