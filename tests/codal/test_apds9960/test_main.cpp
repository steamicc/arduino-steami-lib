// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the APDS-9960: the bus and the events. The driver itself is tested in
// tests/native/test_apds9960, and what every sensor shares (SteamiSampler) in test_bme280.

#include <SteamiAPDS9960.h>
#include <SteamiEvents.h>
#include <unity.h>

#include <memory>

#include "steami_fake_chips.h"

using codal::EventModel;
using codal::fakeTimer;

static codal::STM32I2C i2c;
static EventModel bus;
static std::unique_ptr<SteamiAPDS9960> sensor;

void setUp() {
    sensor.reset();
    fakeTimer = codal::FakeTimer();
    bus = EventModel();
    EventModel::defaultEventBus = &bus;
    i2c = codal::STM32I2C();
    steamiFakeApds9960(i2c, 1000, 300, 200, 100);
    i2c.setRegister(APDS9960_DEFAULT_ADDRESS, APDS9960_REG_STATUS,
                    APDS9960_STATUS_AVALID | APDS9960_STATUS_PVALID);
    i2c.setRegister(APDS9960_DEFAULT_ADDRESS, APDS9960_REG_PDATA, 42);
    sensor = std::make_unique<SteamiAPDS9960>(i2c);
}
void tearDown() {
    sensor.reset();
}

static void check_light(const SteamiAPDS9960::Measure& m) {
    TEST_ASSERT_EQUAL(1000, m.ambient);
    TEST_ASSERT_EQUAL(300, m.red);
    TEST_ASSERT_EQUAL(200, m.green);
    TEST_ASSERT_EQUAL(100, m.blue);
}

// A hand that goes up, in one batch of the FIFO.
static void put_a_gesture() {
    const uint8_t addr = APDS9960_DEFAULT_ADDRESS;
    const uint8_t sets[5][4] = {{200, 50, 100, 100},
                                {150, 100, 100, 100},
                                {100, 100, 100, 100},
                                {100, 150, 100, 100},
                                {50, 200, 100, 100}};
    i2c.setRegister(addr, APDS9960_REG_GSTATUS, APDS9960_GSTATUS_GVALID);
    i2c.setRegister(addr, APDS9960_REG_GFLVL, 5);
    uint8_t reg = APDS9960_REG_GFIFO_U;  // the fake goes on after 0xFF, at 0x00
    for (const auto& set : sets) {
        for (uint8_t value : set) {
            i2c.setRegister(addr, reg++, value);
        }
    }
}

struct Hand {
    void leave(codal::Event) { i2c.setRegister(APDS9960_DEFAULT_ADDRESS, APDS9960_REG_GSTATUS, 0); }
};

void test_reads_the_light() {
    TEST_ASSERT_TRUE(sensor->begin());
    uint16_t value;
    TEST_ASSERT_TRUE(sensor->ambientLight(value));
    TEST_ASSERT_EQUAL(1000, value);
}

void test_an_absent_chip() {
    i2c.remove(APDS9960_DEFAULT_ADDRESS);
    TEST_ASSERT_FALSE(sensor->begin());
    uint16_t value;
    TEST_ASSERT_FALSE(sensor->ambientLight(value));
}

void test_sends_the_light_by_default() {
    sensor->begin();
    TEST_ASSERT_EQUAL(DEVICE_OK, sensor->startEvents(100));
    TEST_ASSERT_EQUAL(0, sensor->last().ambient);
    codal::fiber_sleep(350);
    TEST_ASSERT_EQUAL(3, bus.count(DEVICE_ID_LIGHT_SENSOR));
    TEST_ASSERT_EQUAL(STEAMI_EVT_DATA_UPDATE, bus.sent.back().value);
    TEST_ASSERT_EQUAL(0, bus.count(STEAMI_ID_PROXIMITY));
    check_light(sensor->last());
}

void test_sends_the_proximity_alone() {
    sensor->begin();
    sensor->enableProximitySensor();
    sensor->startEvents(100);
    codal::fiber_sleep(350);
    TEST_ASSERT_EQUAL(3, bus.count(STEAMI_ID_PROXIMITY));
    TEST_ASSERT_EQUAL(0, bus.count(DEVICE_ID_LIGHT_SENSOR));
    TEST_ASSERT_EQUAL(42, sensor->last().proximity);
}

void test_sends_the_light_and_the_proximity() {
    sensor->begin();
    sensor->enableLightSensor();
    sensor->enableProximitySensor();
    sensor->startEvents(100);
    codal::fiber_sleep(350);
    TEST_ASSERT_EQUAL(3, bus.count(STEAMI_ID_PROXIMITY));
    TEST_ASSERT_EQUAL(3, bus.count(DEVICE_ID_LIGHT_SENSOR));
    check_light(sensor->last());
    TEST_ASSERT_EQUAL(42, sensor->last().proximity);
}

void test_sends_a_gesture_when_it_ends() {
    Hand hand;
    bus.listen(1000, 1, &hand, &Hand::leave, 0);
    sensor->begin();
    sensor->enableGestureSensor();
    sensor->startEvents(100);
    codal::fiber_sleep(250);
    TEST_ASSERT_EQUAL(0, bus.count(STEAMI_ID_HAND_GESTURE));

    put_a_gesture();
    codal::system_timer_event_every(60, 1000, 1);
    codal::fiber_sleep(500);
    TEST_ASSERT_EQUAL(1, bus.count(STEAMI_ID_HAND_GESTURE));
    TEST_ASSERT_EQUAL(SteamiAPDS9960::Gesture::UP, sensor->last().gesture);
    for (const auto& e : bus.sent) {
        if (e.source == STEAMI_ID_HAND_GESTURE) {
            TEST_ASSERT_EQUAL(SteamiAPDS9960::Gesture::UP, e.value);
        }
    }
    TEST_ASSERT_EQUAL(0, bus.count(DEVICE_ID_LIGHT_SENSOR));
    TEST_ASSERT_EQUAL(0, bus.count(STEAMI_ID_PROXIMITY));
}

void test_a_failed_measure_sends_nothing_and_keeps_the_last_one() {
    sensor->begin();
    sensor->startEvents(100);
    codal::fiber_sleep(150);
    i2c.failReads = true;
    codal::fiber_sleep(2000);
    TEST_ASSERT_EQUAL(1, bus.count(DEVICE_ID_LIGHT_SENSOR));
    check_light(sensor->last());
    i2c.failReads = false;
    codal::fiber_sleep(1000);
    TEST_ASSERT_GREATER_THAN(1, bus.count(DEVICE_ID_LIGHT_SENSOR));
}

// No measure is ready: the driver waits for it.
void test_stopped_during_a_measure() {
    i2c.setRegister(APDS9960_DEFAULT_ADDRESS, APDS9960_REG_STATUS, 0);
    struct Stopper {
        void stop(codal::Event) {
            sensor->stopEvents();
            i2c.setRegister(APDS9960_DEFAULT_ADDRESS, APDS9960_REG_STATUS, APDS9960_STATUS_AVALID);
        }
    } stopper;
    bus.listen(1000, 1, &stopper, &Stopper::stop, 0);
    sensor->begin();
    sensor->startEvents(100);
    codal::system_timer_event_every(150, 1000, 1);
    codal::fiber_sleep(400);
    TEST_ASSERT_EQUAL(0, bus.count(DEVICE_ID_LIGHT_SENSOR));
    TEST_ASSERT_EQUAL(0, sensor->last().ambient);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_reads_the_light);
    RUN_TEST(test_an_absent_chip);
    RUN_TEST(test_sends_the_light_by_default);
    RUN_TEST(test_sends_the_proximity_alone);
    RUN_TEST(test_sends_the_light_and_the_proximity);
    RUN_TEST(test_sends_a_gesture_when_it_ends);
    RUN_TEST(test_a_failed_measure_sends_nothing_and_keeps_the_last_one);
    RUN_TEST(test_stopped_during_a_measure);
    return UNITY_END();
}
