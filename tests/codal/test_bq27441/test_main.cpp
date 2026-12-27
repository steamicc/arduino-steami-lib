// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the BQ27441: the bus, and the configuration mode with other fibers. The driver
// itself is tested in tests/native/test_bq27441.

#include <SteamiBQ27441.h>
#include <SteamiEvents.h>
#include <unity.h>

#include <memory>

#include "steami_fake_chips.h"

using codal::EventModel;
using codal::fakeTimer;

static codal::STM32I2C i2c;
static EventModel bus;
static std::unique_ptr<SteamiBQ27441> sensor;

// A gauge with its control words, its configuration mode and one block of 32 bytes.
static uint8_t block[32];
static int configurations;
static bool slowConfiguration;

static void set_mode(bool configuration) {
    i2c.setRegister(BQ27441_I2C_ADDRESS, BQ27441_COMMAND_FLAGS,
                    configuration ? BQ27441_FLAG_CFGUPMODE : 0);
}

static uint8_t answer(uint8_t reg, uint8_t value) {
    static uint8_t command;
    if (reg >= BQ27441_EXTENDED_BLOCKDATA && reg < BQ27441_EXTENDED_BLOCKDATA + 32) {
        block[reg - BQ27441_EXTENDED_BLOCKDATA] = value;
    }
    if (reg > 1) {
        return value;
    }
    uint16_t word = 0;
    if (reg == 0) {
        command = value;
        if (command == BQ27441_CONTROL_SET_CFGUPDATE) {
            configurations++;
            set_mode(!slowConfiguration);
        }
        if (command == BQ27441_CONTROL_SOFT_RESET) {
            set_mode(false);
        }
    }
    if (command == BQ27441_CONTROL_DEVICE_TYPE) {
        word = BQ27441_DEVICE_ID;
    }
    return static_cast<uint8_t>(reg == 0 ? word : word >> 8);
}

static void make_a_gauge() {
    for (uint8_t& value : block) {
        value = 0;
    }
    configurations = 0;
    slowConfiguration = false;
    set_mode(false);
    i2c.stored = answer;
}

void setUp() {
    sensor.reset();
    fakeTimer = codal::FakeTimer();
    bus = EventModel();
    EventModel::defaultEventBus = &bus;
    i2c = codal::STM32I2C();
    make_a_gauge();
    sensor = std::make_unique<SteamiBQ27441>(i2c);
}
void tearDown() {
    sensor.reset();
}

void test_begin_sets_the_capacity() {
    TEST_ASSERT_TRUE(sensor->begin());
    TEST_ASSERT_EQUAL(1, configurations);
    TEST_ASSERT_EQUAL(LIPO_BATTERY_CAPACITY >> 8, block[10]);
    TEST_ASSERT_EQUAL(LIPO_BATTERY_CAPACITY & 0xFF, block[11]);
    // The gauge is out of its configuration mode.
    TEST_ASSERT_EQUAL(0, sensor->flags() & BQ27441_FLAG_CFGUPMODE);
}

void test_an_absent_chip() {
    i2c.remove(BQ27441_I2C_ADDRESS);
    TEST_ASSERT_FALSE(sensor->begin());
    TEST_ASSERT_EQUAL(0, sensor->voltageMv());
}

void test_reads_the_battery() {
    TEST_ASSERT_TRUE(sensor->begin());
    steamiFakeBq27441Measurement(i2c, 4150, -23, 87);
    steamiFakeBq27441Health(i2c, 98, 2981);
    TEST_ASSERT_EQUAL(4150, sensor->voltageMv());
    TEST_ASSERT_EQUAL(-23, sensor->currentAverage());
    TEST_ASSERT_EQUAL(87, sensor->stateOfCharge());
    TEST_ASSERT_EQUAL(98, sensor->stateOfHealth());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 24.95f, sensor->temperature());
}

// The gauge takes its time to enter its configuration mode.
void test_the_other_fibers_run_while_the_gauge_gets_ready() {
    slowConfiguration = true;
    static int turns;
    turns = 0;
    struct Other {
        void run(codal::Event) {
            if (++turns == 5) {
                set_mode(true);
            }
        }
    } other;
    bus.listen(1000, 1, &other, &Other::run, 0);
    codal::system_timer_event_every(20, 1000, 1);
    TEST_ASSERT_TRUE(sensor->begin());
    TEST_ASSERT_EQUAL(5, turns);
}

void test_a_gauge_that_never_gets_ready() {
    slowConfiguration = true;
    TEST_ASSERT_FALSE(sensor->begin());
    TEST_ASSERT_GREATER_OR_EQUAL(BQ27441_I2C_TIMEOUT, codal::fakeTimer.now);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_begin_sets_the_capacity);
    RUN_TEST(test_an_absent_chip);
    RUN_TEST(test_reads_the_battery);
    RUN_TEST(test_the_other_fibers_run_while_the_gauge_gets_ready);
    RUN_TEST(test_a_gauge_that_never_gets_ready);
    return UNITY_END();
}
