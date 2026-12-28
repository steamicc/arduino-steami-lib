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

// A gauge with its control words, its configuration mode and one block of 32 bytes. As the real
// one, a soft reset makes it start again for a while, and seals it. It then refuses the unseal keys
// for 4 s, and a refused key starts this time again.
static uint8_t block[32];
static int configurations;
static bool slowConfiguration;
static uint64_t readyAt;
static bool isSealed;
static uint64_t keysFrom;
static int keys;
static bool otherKey;

static void set_mode(bool configuration) {
    i2c.setRegister(BQ27441_I2C_ADDRESS, BQ27441_COMMAND_FLAGS,
                    configuration ? BQ27441_FLAG_CFGUPMODE : 0);
}

static void reset_the_gauge() {
    set_mode(false);
    readyAt = fakeTimer.now + 1100;
    isSealed = true;
    keysFrom = fakeTimer.now + 4000;
    // DesignCapacity(), low byte first, from the block, high byte first.
    i2c.setRegister(BQ27441_I2C_ADDRESS, BQ27441_EXTENDED_CAPACITY, block[11]);
    i2c.setRegister(BQ27441_I2C_ADDRESS, BQ27441_EXTENDED_CAPACITY + 1, block[10]);
}

static void get_command(uint16_t command) {
    if (command == BQ27441_UNSEAL_KEY) {
        if (otherKey || fakeTimer.now < keysFrom) {
            keysFrom = fakeTimer.now + 4000;
        } else if (++keys == 2) {
            isSealed = false;
        }
        return;
    }
    keys = 0;
    if (command == BQ27441_CONTROL_SEALED) {
        isSealed = true;
        keysFrom = fakeTimer.now + 4000;
    }
    if (command == BQ27441_CONTROL_SET_CFGUPDATE && !isSealed && fakeTimer.now >= readyAt) {
        configurations++;
        set_mode(!slowConfiguration);
    }
    if (command == BQ27441_CONTROL_SOFT_RESET) {
        reset_the_gauge();
    }
}

static uint8_t answer(uint8_t reg, uint8_t value) {
    static uint8_t low;
    if (reg >= BQ27441_EXTENDED_BLOCKDATA && reg < BQ27441_EXTENDED_BLOCKDATA + 32) {
        block[reg - BQ27441_EXTENDED_BLOCKDATA] = value;
    }
    if (reg > 1) {
        return value;
    }
    uint16_t word = 0;
    if (reg == 0) {
        low = value;
    } else {
        get_command(static_cast<uint16_t>(value << 8 | low));
    }
    if (low == BQ27441_CONTROL_DEVICE_TYPE) {
        word = BQ27441_DEVICE_ID;
    }
    if (low == BQ27441_CONTROL_STATUS) {
        word = static_cast<uint16_t>((fakeTimer.now >= readyAt ? BQ27441_STATUS_INITCOMP : 0) |
                                     (isSealed ? BQ27441_STATUS_SS : 0));
    }
    return static_cast<uint8_t>(reg == 0 ? word : word >> 8);
}

static void make_a_gauge() {
    for (uint8_t& value : block) {
        value = 0;
    }
    configurations = 0;
    slowConfiguration = false;
    readyAt = 0;
    isSealed = true;
    keysFrom = 0;
    keys = 0;
    otherKey = false;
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

// The bus runs at 400 kHz: the gauge needs it free for 66 us after each packet.
void test_the_bus_stays_free_after_each_packet() {
    const uint64_t before = fakeTimer.waitedUs;
    sensor->voltageMv();
    TEST_ASSERT_EQUAL(66, fakeTimer.waitedUs - before);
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

void test_begin_twice_writes_the_capacity_once() {
    TEST_ASSERT_TRUE(sensor->begin());
    const uint64_t start = fakeTimer.now;
    TEST_ASSERT_TRUE(sensor->begin());
    TEST_ASSERT_EQUAL(1, configurations);
    TEST_ASSERT_LESS_THAN(100, fakeTimer.now - start);
}

// Each write ends with a soft reset: the next one waits for the end of the refusal.
void test_two_capacities_in_a_row() {
    TEST_ASSERT_TRUE(sensor->setCapacity(650));
    TEST_ASSERT_TRUE(sensor->setCapacity(1200));
    TEST_ASSERT_EQUAL(2, configurations);
    TEST_ASSERT_EQUAL(1200, block[10] << 8 | block[11]);
    TEST_ASSERT_TRUE(isSealed);  // as it was found
}

void test_a_gauge_that_never_initialises() {
    readyAt = UINT64_MAX;
    TEST_ASSERT_FALSE(sensor->begin());
    TEST_ASSERT_EQUAL(0, configurations);
}

void test_a_gauge_that_stays_sealed() {
    otherKey = true;
    TEST_ASSERT_FALSE(sensor->begin());
    TEST_ASSERT_EQUAL(0, configurations);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_begin_sets_the_capacity);
    RUN_TEST(test_an_absent_chip);
    RUN_TEST(test_reads_the_battery);
    RUN_TEST(test_the_bus_stays_free_after_each_packet);
    RUN_TEST(test_the_other_fibers_run_while_the_gauge_gets_ready);
    RUN_TEST(test_a_gauge_that_never_gets_ready);
    RUN_TEST(test_begin_twice_writes_the_capacity_once);
    RUN_TEST(test_two_capacities_in_a_row);
    RUN_TEST(test_a_gauge_that_never_initialises);
    RUN_TEST(test_a_gauge_that_stays_sealed);
    return UNITY_END();
}
