// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the LIS2MDL: the bus and the events. The driver itself is tested in
// tests/native/test_lis2mdl, and what every sensor shares (SteamiSampler) in test_bme280.

#include <SteamiEvents.h>
#include <SteamiLIS2MDL.h>
#include <unity.h>

#include <memory>

#include "steami_fake_chips.h"

using codal::EventModel;
using codal::fakeTimer;

static codal::STM32I2C i2c;
static EventModel bus;
static std::unique_ptr<SteamiLIS2MDL> sensor;

void setUp() {
    sensor.reset();
    fakeTimer = codal::FakeTimer();
    bus = EventModel();
    EventModel::defaultEventBus = &bus;
    i2c = codal::STM32I2C();
    steamiFakeLis2mdl(i2c, -200, 0, 300);
    sensor = std::make_unique<SteamiLIS2MDL>(i2c);
}
void tearDown() {
    sensor.reset();
}

static void check_values(const SteamiLIS2MDL::Measure& m) {
    TEST_ASSERT_EQUAL(-200, m.raw.x);
    TEST_ASSERT_EQUAL(0, m.raw.y);
    TEST_ASSERT_EQUAL(300, m.raw.z);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -30.0f, m.ut.x);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, m.ut.y);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 45.0f, m.ut.z);
}

void test_reads_the_values() {
    TEST_ASSERT_TRUE(sensor->begin());
    check_values({sensor->magneticField(), sensor->magneticFieldUt()});
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 90.0f, sensor->headingFlatOnly());
}

void test_an_absent_chip() {
    i2c.remove(LIS2MDL_I2C_ADDR);
    TEST_ASSERT_FALSE(sensor->begin());
    TEST_ASSERT_TRUE(isnan(sensor->headingFlatOnly()));
}

void test_sends_the_field() {
    sensor->begin();
    TEST_ASSERT_EQUAL(DEVICE_OK, sensor->startEvents(100));
    TEST_ASSERT_TRUE(isnan(sensor->last().ut.x));
    codal::fiber_sleep(350);
    TEST_ASSERT_EQUAL(3, bus.count(DEVICE_ID_COMPASS));
    TEST_ASSERT_EQUAL(STEAMI_EVT_DATA_UPDATE, bus.sent.back().value);
    check_values(sensor->last());
}

void test_a_heading_from_the_last_measure_makes_no_bus_traffic() {
    sensor->begin();
    sensor->startEvents(100);
    codal::fiber_sleep(150);
    const size_t before = i2c.frames.size();
    const MagneticField& f = sensor->last().raw;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 90.0f, sensor->headingFromVectors(f.x, f.y, f.z));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 90.0f,
                             sensor->headingFromVectorsTilt(f.x, f.y, f.z, 0.0f, 0.0f, -1.0f));
    TEST_ASSERT_EQUAL(before, i2c.frames.size());
}

void test_a_failed_measure_sends_nothing_and_keeps_the_last_one() {
    sensor->begin();
    sensor->startEvents(100);
    codal::fiber_sleep(150);
    i2c.failReads = true;
    codal::fiber_sleep(500);
    TEST_ASSERT_EQUAL(1, bus.count(DEVICE_ID_COMPASS));
    check_values(sensor->last());
    i2c.failReads = false;
    codal::fiber_sleep(300);
    TEST_ASSERT_GREATER_THAN(1, bus.count(DEVICE_ID_COMPASS));
}

// Idle, a measure waits up to 100 ms for the chip.
void test_stopped_during_a_measure() {
    sensor->begin();
    sensor->powerOff();
    i2c.setRegister(LIS2MDL_I2C_ADDR, LIS2MDL_STATUS_REG, 0);
    struct Stopper {
        void stop(codal::Event) {
            sensor->stopEvents();
            i2c.setRegister(LIS2MDL_I2C_ADDR, LIS2MDL_STATUS_REG, 0x08);
        }
    } stopper;
    bus.listen(1000, 1, &stopper, &Stopper::stop, 0);
    sensor->startEvents(100);
    codal::system_timer_event_every(150, 1000, 1);
    codal::fiber_sleep(400);
    TEST_ASSERT_EQUAL(0, bus.count(DEVICE_ID_COMPASS));
    TEST_ASSERT_TRUE(isnan(sensor->last().ut.x));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_reads_the_values);
    RUN_TEST(test_an_absent_chip);
    RUN_TEST(test_sends_the_field);
    RUN_TEST(test_a_heading_from_the_last_measure_makes_no_bus_traffic);
    RUN_TEST(test_a_failed_measure_sends_nothing_and_keeps_the_last_one);
    RUN_TEST(test_stopped_during_a_measure);
    return UNITY_END();
}
