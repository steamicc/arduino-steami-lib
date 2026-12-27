// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the ISM330DL: the bus, the time and the events. The driver itself is tested in
// tests/native/test_ism330dl, and what every sensor shares (SteamiSampler) in test_bme280.

#include <SteamiEvents.h>
#include <SteamiISM330DL.h>
#include <unity.h>

#include <memory>

using codal::EventModel;
using codal::fakeTimer;

static codal::STM32I2C i2c;
static EventModel bus;
static std::unique_ptr<SteamiISM330DL> sensor;

static void set_vector(uint8_t reg, int16_t x, int16_t y, int16_t z) {
    for (int16_t v : {x, y, z}) {
        i2c.setRegister(ISM330DL_DEFAULT_ADDRESS, reg++, v & 0xFF);
        i2c.setRegister(ISM330DL_DEFAULT_ADDRESS, reg++, (v >> 8) & 0xFF);
    }
}

void setUp() {
    sensor.reset();
    fakeTimer = codal::FakeTimer();
    bus = EventModel();
    EventModel::defaultEventBus = &bus;
    i2c = codal::STM32I2C();
    i2c.setRegister(ISM330DL_DEFAULT_ADDRESS, ISM330DL_REG_WHO_AM_I, ISM330DL_WHO_AM_I_VALUE);
    i2c.setRegister(ISM330DL_DEFAULT_ADDRESS, ISM330DL_REG_STATUS, ISM330DL_STATUS_ALL_READY);
    set_vector(ISM330DL_REG_OUTX_L_XL, 1000, -2000, -16393);
    set_vector(ISM330DL_REG_OUTX_L_G, 1000, -2000, 0);
    // The reset ends at once.
    i2c.stored = [](uint8_t reg, uint8_t value) -> uint8_t {
        return reg == ISM330DL_REG_CTRL3_C ? value & ~ISM330DL_CTRL3_C_SW_RESET : value;
    };
    sensor = std::make_unique<SteamiISM330DL>(i2c);
}
void tearDown() {
    sensor.reset();
}

static void check_values(const SteamiISM330DL::Measure& m) {
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.061f, m.accelerationG.x);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -0.122f, m.accelerationG.y);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -1.0f, m.accelerationG.z);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 8.75f, m.gyroscopeDps.x);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -17.5f, m.gyroscopeDps.y);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, m.gyroscopeDps.z);
}

void test_reads_the_values() {
    TEST_ASSERT_TRUE(sensor->begin());
    SteamiISM330DL::Measure m;
    TEST_ASSERT_TRUE(sensor->accelerationG(m.accelerationG));
    TEST_ASSERT_TRUE(sensor->gyroscopeDps(m.gyroscopeDps));
    check_values(m);
    SteamiISM330DL::Orientation orientation;
    TEST_ASSERT_TRUE(sensor->orientation(orientation));
    TEST_ASSERT_EQUAL_STRING("SCREEN_UP", SteamiISM330DL::orientationToString(orientation));
}

void test_an_absent_chip() {
    i2c.remove(ISM330DL_DEFAULT_ADDRESS);
    TEST_ASSERT_FALSE(sensor->begin());
    SteamiISM330DL::Vector3 v;
    TEST_ASSERT_FALSE(sensor->accelerationG(v));
}

void test_begin_waits_for_the_gyroscope_without_blocking_the_fibers() {
    codal::system_timer_event_every(10, 1000, 1);
    sensor->begin();
    TEST_ASSERT_GREATER_OR_EQUAL(99, fakeTimer.now);
    TEST_ASSERT_GREATER_OR_EQUAL(9, bus.count(1000));
}

void test_sends_the_acceleration_and_the_rotation() {
    sensor->begin();
    TEST_ASSERT_EQUAL(DEVICE_OK, sensor->startEvents(20));
    TEST_ASSERT_TRUE(isnan(sensor->last().accelerationG.x));
    TEST_ASSERT_TRUE(isnan(sensor->last().gyroscopeDps.z));
    codal::fiber_sleep(70);
    TEST_ASSERT_EQUAL(3, bus.count(DEVICE_ID_ACCELEROMETER));
    TEST_ASSERT_EQUAL(3, bus.count(DEVICE_ID_GYROSCOPE));
    TEST_ASSERT_EQUAL(STEAMI_EVT_DATA_UPDATE, bus.sent.back().value);
    check_values(sensor->last());
}

void test_a_failed_measure_sends_nothing_and_keeps_the_last_one() {
    sensor->begin();
    sensor->startEvents(20);
    codal::fiber_sleep(30);
    i2c.failReads = true;
    codal::fiber_sleep(100);
    TEST_ASSERT_EQUAL(1, bus.count(DEVICE_ID_ACCELEROMETER));
    check_values(sensor->last());
    i2c.failReads = false;
    codal::fiber_sleep(100);
    TEST_ASSERT_GREATER_THAN(1, bus.count(DEVICE_ID_ACCELEROMETER));
}

// Powered down, the first measure wakes the chip up and waits for the gyroscope.
void test_stopped_during_a_measure() {
    sensor->begin();
    sensor->powerOff();
    struct Stopper {
        void stop(codal::Event) { sensor->stopEvents(); }
    } stopper;
    bus.listen(1000, 1, &stopper, &Stopper::stop, 0);
    sensor->startEvents(100);
    codal::system_timer_event_every(150, 1000, 1);
    codal::fiber_sleep(400);
    TEST_ASSERT_EQUAL(0, bus.count(DEVICE_ID_ACCELEROMETER));
    TEST_ASSERT_TRUE(isnan(sensor->last().accelerationG.x));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_reads_the_values);
    RUN_TEST(test_an_absent_chip);
    RUN_TEST(test_begin_waits_for_the_gyroscope_without_blocking_the_fibers);
    RUN_TEST(test_sends_the_acceleration_and_the_rotation);
    RUN_TEST(test_a_failed_measure_sends_nothing_and_keeps_the_last_one);
    RUN_TEST(test_stopped_during_a_measure);
    return UNITY_END();
}
