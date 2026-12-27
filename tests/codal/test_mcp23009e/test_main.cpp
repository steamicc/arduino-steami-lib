// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the MCP23009E: the bus, the reset pin and poll(). The driver itself is tested
// in tests/native/test_mcp23009e.

#include <SteamiMCP23009E.h>
#include <unity.h>

#include <memory>
#include <vector>

#include "steami_fake_chips.h"

using codal::EventModel;
using codal::fakeTimer;

static codal::STM32I2C i2c;
static codal::STM32Pin resetPin;
static EventModel bus;
static std::unique_ptr<SteamiMCP23009E> expander;

void setUp() {
    expander.reset();
    fakeTimer = codal::FakeTimer();
    bus = EventModel();
    EventModel::defaultEventBus = &bus;
    i2c = codal::STM32I2C();
    resetPin.levels.clear();
    steamiFakeMcp23009e(i2c, 0xF0);  // no button pressed
    expander = std::make_unique<SteamiMCP23009E>(i2c, resetPin);
}
void tearDown() {
    expander.reset();
}

constexpr uint8_t UP = 1 << MCP23009_BTN_UP;

// What the chip gives after a change: INTF, INTCAP, then GPIO.
static void change(uint8_t flags, uint8_t captured, uint8_t now) {
    i2c.setRegister(MCP23009_I2C_ADDR, MCP23009_INTF, flags);
    i2c.setRegister(MCP23009_I2C_ADDR, MCP23009_INTCAP, captured);
    i2c.setRegister(MCP23009_I2C_ADDR, MCP23009_GPIO, now);
}

void test_begin_resets_the_chip() {
    TEST_ASSERT_TRUE(expander->begin());
    TEST_ASSERT_EQUAL(2, resetPin.levels.size());
    TEST_ASSERT_EQUAL(0, resetPin.levels[0]);
    TEST_ASSERT_EQUAL(1, resetPin.levels[1]);
}

void test_an_absent_chip() {
    i2c.remove(MCP23009_I2C_ADDR);
    TEST_ASSERT_FALSE(expander->begin());
    uint8_t value = 0x55;
    TEST_ASSERT_FALSE(expander->gpio(value));
    TEST_ASSERT_EQUAL(0x55, value);
}

void test_power_off_holds_the_reset() {
    expander->begin();
    expander->powerOff();
    TEST_ASSERT_EQUAL(0, resetPin.levels.back());
    expander->powerOn();
    TEST_ASSERT_EQUAL(1, resetPin.levels.back());
}

void test_reads_a_button() {
    expander->begin();
    expander->setup(MCP23009_BTN_UP, MCP23009_DIR_INPUT, MCP23009_PULLUP);
    TEST_ASSERT_EQUAL(MCP23009_LOGIC_HIGH, expander->getLevel(MCP23009_BTN_UP));
    change(0, 0, 0xF0 & ~UP);
    TEST_ASSERT_EQUAL(MCP23009_LOGIC_LOW, expander->getLevel(MCP23009_BTN_UP));
}

// Without an interrupt line, poll() reads the chip at each call.
void test_poll_reports_a_change() {
    std::vector<int> levels;
    expander->begin();
    TEST_ASSERT_TRUE(expander->interruptOnChange(MCP23009_BTN_UP,
                                                 [&](uint8_t level) { levels.push_back(level); }));
    expander->poll();
    TEST_ASSERT_EQUAL(0, levels.size());
    change(0, 0, 0xF0 & ~UP);
    expander->poll();
    TEST_ASSERT_EQUAL(1, levels.size());
    TEST_ASSERT_EQUAL(0, levels[0]);
}

void test_poll_reports_a_tap_already_over() {
    std::vector<int> levels;
    expander->begin();
    expander->interruptOnChange(MCP23009_BTN_UP, [&](uint8_t level) { levels.push_back(level); });
    change(UP, 0xF0 & ~UP, 0xF0);
    expander->poll();
    TEST_ASSERT_EQUAL(2, levels.size());
    TEST_ASSERT_EQUAL(0, levels[0]);
    TEST_ASSERT_EQUAL(1, levels[1]);
}

void test_a_failed_poll_reports_nothing() {
    int calls = 0;
    expander->begin();
    expander->interruptOnChange(MCP23009_BTN_UP, [&](uint8_t) { calls++; });
    i2c.failReads = true;
    expander->poll();
    TEST_ASSERT_EQUAL(0, calls);
}

void test_a_pin_object() {
    expander->begin();
    MCP23009Pin pin(*expander, MCP23009_GPIO1, MCP23009Pin::OUT);
    pin.on();
    TEST_ASSERT_EQUAL(1, expander->getOlat() & 1);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_begin_resets_the_chip);
    RUN_TEST(test_an_absent_chip);
    RUN_TEST(test_power_off_holds_the_reset);
    RUN_TEST(test_reads_a_button);
    RUN_TEST(test_poll_reports_a_change);
    RUN_TEST(test_poll_reports_a_tap_already_over);
    RUN_TEST(test_a_failed_poll_reports_nothing);
    RUN_TEST(test_a_pin_object);
    return UNITY_END();
}
