// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the BME280: the bus, the time and the events. The driver itself is tested in
// tests/native/test_bme280.

#include <SteamiBME280.h>
#include <SteamiEvents.h>
#include <SteamiTime.h>
#include <unity.h>

#include <memory>

#include "steami_fake_chips.h"

using codal::EventModel;
using codal::fakeTimer;

static codal::STM32I2C i2c;
static EventModel bus;
static std::unique_ptr<SteamiBME280> sensor;

void setUp() {
    sensor.reset();
    fakeTimer = codal::FakeTimer();
    bus = EventModel();
    EventModel::defaultEventBus = &bus;
    i2c = codal::STM32I2C();
    steamiFakeBme280(i2c);
    // The chip goes back to sleep by itself after a forced conversion.
    i2c.stored = [](uint8_t reg, uint8_t value) -> uint8_t {
        const bool forced = (value & BME280_MODE_MASK) == BME280_MODE_FORCED;
        return reg == BME280_REG_CTRL_MEAS && forced ? value & ~BME280_MODE_MASK : value;
    };
    sensor = std::make_unique<SteamiBME280>(i2c);
}
void tearDown() {
    sensor.reset();
}

static void check_datasheet_values(const SteamiBME280::ReadResult& r) {
    TEST_ASSERT_FLOAT_WITHIN(0.005f, 25.08f, r.temperature);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 55.3535f, r.humidity);
    TEST_ASSERT_FLOAT_WITHIN(0.005f, 1006.5325f, r.pressure);
}

// ---------------------------------------------------------------- Bus and time

void test_reads_the_values_of_the_datasheet() {
    TEST_ASSERT_TRUE(sensor->begin());
    check_datasheet_values(sensor->read());
}

void test_the_bus_gets_8_bit_addresses_and_a_repeated_start() {
    TEST_ASSERT_EQUAL_HEX8(BME280_CHIP_ID_VALUE, sensor->deviceId());
    TEST_ASSERT_EQUAL(1, i2c.frames.size());
    TEST_ASSERT_EQUAL_HEX16(0xEC, i2c.frames[0].address);
    TEST_ASSERT_EQUAL(1, i2c.frames[0].bytes.size());
    TEST_ASSERT_EQUAL_HEX8(BME280_REG_CHIP_ID, i2c.frames[0].bytes[0]);
    TEST_ASSERT_TRUE(i2c.frames[0].repeated);
}

void test_a_register_is_written_in_one_frame_with_a_stop() {
    sensor->setOversampling(BME280_OSRS_KEEP, BME280_OSRS_KEEP, BME280_OSRS_X4);
    TEST_ASSERT_EQUAL(2, i2c.frames[0].bytes.size());
    TEST_ASSERT_EQUAL_HEX8(BME280_REG_CTRL_HUM, i2c.frames[0].bytes[0]);
    TEST_ASSERT_EQUAL_HEX8(BME280_OSRS_X4, i2c.frames[0].bytes[1]);
    TEST_ASSERT_FALSE(i2c.frames[0].repeated);
}

void test_reads_256_bytes_at_once() {
    for (int i = 0; i < 256; i++) {
        i2c.setRegister(0x50, i, 255 - i);
    }
    SteamiI2cDevice chip(i2c, 0x50);
    uint8_t data[256];
    TEST_ASSERT_TRUE(chip.i2cRead(0, data, sizeof(data)));
    TEST_ASSERT_EQUAL(255, data[0]);
    TEST_ASSERT_EQUAL(0, data[255]);
}

void test_a_failed_read_gives_zeros() {
    SteamiI2cDevice chip(i2c, BME280_DEFAULT_ADDRESS);
    i2c.failReads = true;
    uint8_t data[2] = {1, 2};
    TEST_ASSERT_FALSE(chip.i2cRead(BME280_REG_CHIP_ID, data, 2));
    TEST_ASSERT_EQUAL(0, data[0]);
    TEST_ASSERT_EQUAL(0, data[1]);
}

void test_an_absent_chip() {
    i2c.remove(BME280_DEFAULT_ADDRESS);
    TEST_ASSERT_FALSE(sensor->begin());
    TEST_ASSERT_TRUE(isnan(sensor->temperature()));
}

void test_the_time_is_the_one_of_codal() {
    steamiSleepMs(30);
    TEST_ASSERT_EQUAL(30, fakeTimer.now);
    TEST_ASSERT_EQUAL(30, steamiMillis());
    fakeTimer.now = 0x100000005;  // the time of CODAL is on 64 bits
    TEST_ASSERT_EQUAL(5, steamiMillis());
}

// ---------------------------------------------------------------- Events

void test_sends_three_events_at_each_period() {
    sensor->begin();
    TEST_ASSERT_EQUAL(DEVICE_OK, sensor->startEvents(100));
    TEST_ASSERT_TRUE(isnan(sensor->last().temperature));

    codal::fiber_sleep(350);

    TEST_ASSERT_EQUAL(3, bus.count(DEVICE_ID_THERMOMETER));
    TEST_ASSERT_EQUAL(3, bus.count(DEVICE_ID_HUMIDITY));
    TEST_ASSERT_EQUAL(3, bus.count(DEVICE_ID_PRESSURE));
    TEST_ASSERT_EQUAL(STEAMI_EVT_DATA_UPDATE, bus.sent.back().value);
    check_datasheet_values(sensor->last());
}

void test_last_makes_no_bus_traffic() {
    sensor->begin();
    sensor->startEvents(100);
    codal::fiber_sleep(150);
    const size_t before = i2c.frames.size();
    check_datasheet_values(sensor->last());
    TEST_ASSERT_EQUAL(before, i2c.frames.size());
}

void test_stops() {
    sensor->begin();
    sensor->startEvents(100);
    codal::fiber_sleep(150);
    sensor->stopEvents();
    codal::fiber_sleep(500);
    TEST_ASSERT_EQUAL(1, bus.count(DEVICE_ID_PRESSURE));
    TEST_ASSERT_EQUAL(0, fakeTimer.ticks.size());
}

// The bus refuses a listener that was just removed: a second start must not fail.
void test_starts_again_with_another_period() {
    sensor->begin();
    TEST_ASSERT_EQUAL(DEVICE_OK, sensor->startEvents(100));
    TEST_ASSERT_EQUAL(DEVICE_OK, sensor->startEvents(50));
    TEST_ASSERT_EQUAL(1, bus.active());
    codal::fiber_sleep(220);
    TEST_ASSERT_EQUAL(4, bus.count(DEVICE_ID_PRESSURE));

    sensor->stopEvents();
    TEST_ASSERT_EQUAL(DEVICE_OK, sensor->startEvents(100));
    codal::fiber_sleep(150);
    TEST_ASSERT_EQUAL(5, bus.count(DEVICE_ID_PRESSURE));
}

void test_a_failed_measure_sends_nothing_and_keeps_the_last_one() {
    sensor->begin();
    sensor->startEvents(100);
    codal::fiber_sleep(150);
    i2c.failReads = true;
    codal::fiber_sleep(200);
    TEST_ASSERT_EQUAL(1, bus.count(DEVICE_ID_PRESSURE));
    check_datasheet_values(sensor->last());
    i2c.failReads = false;
    codal::fiber_sleep(300);
    TEST_ASSERT_GREATER_THAN(1, bus.count(DEVICE_ID_PRESSURE));
}

void test_without_begin_no_event() {
    TEST_ASSERT_EQUAL(DEVICE_OK, sensor->startEvents(100));
    codal::fiber_sleep(500);
    TEST_ASSERT_EQUAL(0, bus.count(DEVICE_ID_PRESSURE));
}

// A measure takes about 10 ms.
void test_a_tick_during_a_measure_is_lost() {
    sensor->begin();
    sensor->startEvents(5);
    codal::fiber_sleep(200);
    TEST_ASSERT_GREATER_THAN(0, bus.dropped);
    TEST_ASSERT_GREATER_THAN(5, bus.count(DEVICE_ID_PRESSURE));
    check_datasheet_values(sensor->last());
}

struct Stopper {
    void stop(codal::Event) { sensor->stopEvents(); }
};

void test_stopped_during_a_measure() {
    Stopper stopper;
    bus.listen(1000, 1, &stopper, &Stopper::stop, 0);
    sensor->begin();
    sensor->startEvents(100);
    codal::system_timer_event_every(103, 1000, 1);  // 3 ms after the measure starts
    codal::fiber_sleep(300);
    TEST_ASSERT_EQUAL(0, bus.count(DEVICE_ID_PRESSURE));
    TEST_ASSERT_TRUE(isnan(sensor->last().temperature));
}

void test_two_sensors_have_their_own_ticks() {
    SteamiBME280 other(i2c, BME280_ALT_ADDRESS);  // absent
    sensor->begin();
    sensor->startEvents(100);
    other.startEvents(100);
    other.stopEvents();
    codal::fiber_sleep(250);
    TEST_ASSERT_EQUAL(2, bus.count(DEVICE_ID_PRESSURE));
}

void test_tells_why_it_cannot_start() {
    sensor->begin();
    TEST_ASSERT_EQUAL(DEVICE_INVALID_PARAMETER, sensor->startEvents(0));

    bus.full = true;
    TEST_ASSERT_EQUAL(DEVICE_NOT_SUPPORTED, sensor->startEvents(100));
    bus.full = false;

    fakeTimer.slots = 0;
    TEST_ASSERT_EQUAL(DEVICE_NO_RESOURCES, sensor->startEvents(100));
    fakeTimer.slots = 10;

    EventModel::defaultEventBus = nullptr;
    TEST_ASSERT_EQUAL(DEVICE_NOT_SUPPORTED, sensor->startEvents(100));
    EventModel::defaultEventBus = &bus;

    TEST_ASSERT_EQUAL(0, fakeTimer.ticks.size());
    TEST_ASSERT_EQUAL(DEVICE_OK, sensor->startEvents(100));
}

void test_the_end_of_the_object_leaves_nothing() {
    sensor->begin();
    sensor->startEvents(100);
    sensor.reset();
    TEST_ASSERT_EQUAL(0, bus.active());
    TEST_ASSERT_EQUAL(0, fakeTimer.ticks.size());
    codal::fiber_sleep(300);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_reads_the_values_of_the_datasheet);
    RUN_TEST(test_the_bus_gets_8_bit_addresses_and_a_repeated_start);
    RUN_TEST(test_a_register_is_written_in_one_frame_with_a_stop);
    RUN_TEST(test_reads_256_bytes_at_once);
    RUN_TEST(test_a_failed_read_gives_zeros);
    RUN_TEST(test_an_absent_chip);
    RUN_TEST(test_the_time_is_the_one_of_codal);
    RUN_TEST(test_sends_three_events_at_each_period);
    RUN_TEST(test_last_makes_no_bus_traffic);
    RUN_TEST(test_stops);
    RUN_TEST(test_starts_again_with_another_period);
    RUN_TEST(test_a_failed_measure_sends_nothing_and_keeps_the_last_one);
    RUN_TEST(test_without_begin_no_event);
    RUN_TEST(test_a_tick_during_a_measure_is_lost);
    RUN_TEST(test_stopped_during_a_measure);
    RUN_TEST(test_two_sensors_have_their_own_ticks);
    RUN_TEST(test_tells_why_it_cannot_start);
    RUN_TEST(test_the_end_of_the_object_leaves_nothing);
    return UNITY_END();
}
