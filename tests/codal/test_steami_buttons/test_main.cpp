// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the buttons: the interrupts of A, B and MENU, the D-PAD, the events, and two
// fibers. The debounce itself is tested in tests/native/test_steami_functions.

#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiButtonEvents.h>
#include <SteamiButtons.h>
#include <SteamiEvents.h>
#include <unity.h>

#include <memory>

#include "FakeFibers.h"
#include "steami_fake_mcp23009.h"

using codal::advanceTime;
using codal::EventModel;
using codal::fakeTimer;

static std::unique_ptr<codal::STeaMi> steami;
static FakeMCP23009 expander;
static EventModel bus;

static void quiet(const char*) {}

void setUp() {
    Steami.end();
    Steami.setLogger(&quiet);
    fakeTimer = codal::FakeTimer();
    bus = EventModel();
    EventModel::defaultEventBus = &bus;
    if (!steami) {
        steami = std::make_unique<codal::STeaMi>();
    }
    steami->io = codal::STeaMiIO();
    steami->i2cInt = codal::STM32I2C();
    expander.reset();
    steami->i2cInt.attachDevice(MCP23009_I2C_ADDR, &expander);
    Steami.begin(SteamiRelease::V1C);
}
void tearDown() {}

static void tap(codal::STM32Pin& pin, unsigned long ms) {
    pin.drive(0);
    advanceTime(ms);
    pin.drive(1);
    advanceTime(ms);
}

// ---------------------------------------------------------------- Pins

void test_begin_sets_the_pins_up() {
    SteamiButtons buttons;
    TEST_ASSERT_TRUE(buttons.begin());
    for (codal::STM32Pin* pin :
         {&steami->io.buttonA, &steami->io.buttonB, &steami->io.buttonMenu}) {
        TEST_ASSERT_TRUE(pin->pull == codal::PullMode::Up);
        TEST_ASSERT_EQUAL(DEVICE_PIN_INTERRUPT_ON_EDGE, pin->eventType);
        TEST_ASSERT_EQUAL(0, pin->levels.size());
    }
    // It shares the interrupt line of MENU.
    TEST_ASSERT_EQUAL(0, steami->io.irqExpander.eventType);
}

void test_a_tap_between_two_calls_is_seen_on_the_right_button() {
    SteamiButtons buttons;
    const SteamiButton names[] = {SteamiButton::A, SteamiButton::B, SteamiButton::MENU};
    codal::STM32Pin* const pins[] = {&steami->io.buttonA, &steami->io.buttonB,
                                     &steami->io.buttonMenu};
    TEST_ASSERT_FALSE(buttons.isPressed(SteamiButton::A));
    advanceTime(30);
    for (int i = 0; i < 3; i++) {
        tap(*pins[i], 50);
        for (int k = 0; k < 3; k++) {
            TEST_ASSERT_EQUAL(k == i, buttons.wasPressed(names[k]));
            TEST_ASSERT_EQUAL(k == i, buttons.wasReleased(names[k]));
        }
    }
}

void test_the_dpad() {
    SteamiButtons buttons;
    TEST_ASSERT_FALSE(buttons.isPressed(SteamiButton::LEFT));
    advanceTime(30);
    expander.press(MCP23009_BTN_LEFT);
    TEST_ASSERT_TRUE(buttons.isPressed(SteamiButton::LEFT));
    TEST_ASSERT_FALSE(buttons.isPressed(SteamiButton::RIGHT));
    expander.release(MCP23009_BTN_LEFT);
    advanceTime(30);
    TEST_ASSERT_TRUE(buttons.wasReleased(SteamiButton::LEFT));
}

void test_without_the_expander_a_still_works() {
    expander.held = true;  // it answers nothing
    SteamiButtons buttons;
    TEST_ASSERT_FALSE(buttons.begin());
    TEST_ASSERT_FALSE(buttons.isPressed(SteamiButton::A));
    advanceTime(30);
    steami->io.buttonA.drive(0);
    TEST_ASSERT_TRUE(buttons.isPressed(SteamiButton::A));
    TEST_ASSERT_FALSE(buttons.isPressed(SteamiButton::UP));
}

void test_an_interrupt_after_the_object_is_harmless() {
    {
        SteamiButtons buttons;
        buttons.begin();
    }
    tap(steami->io.buttonA, 50);
}

// ---------------------------------------------------------------- Events

// The events of the buttons, without the ticks of the sampler.
static std::vector<codal::Event> buttonEvents() {
    std::vector<codal::Event> events;
    for (const auto& e : bus.sent) {
        if (e.source != STEAMI_ID_SAMPLER) {
            events.push_back(e);
        }
    }
    bus.sent.clear();
    return events;
}

static void expectTap(uint16_t source) {
    const auto events = buttonEvents();
    TEST_ASSERT_EQUAL(2, events.size());
    TEST_ASSERT_EQUAL(source, events[0].source);
    TEST_ASSERT_EQUAL(DEVICE_BUTTON_EVT_DOWN, events[0].value);
    TEST_ASSERT_EQUAL(source, events[1].source);
    TEST_ASSERT_EQUAL(DEVICE_BUTTON_EVT_UP, events[1].value);
}

void test_the_events_of_the_seven_buttons() {
    SteamiButtonEvents events;
    TEST_ASSERT_EQUAL(DEVICE_OK, events.startEvents());
    advanceTime(100);
    TEST_ASSERT_EQUAL(0, buttonEvents().size());

    tap(steami->io.buttonA, 100);
    expectTap(DEVICE_ID_BUTTON_A);
    tap(steami->io.buttonB, 100);
    expectTap(DEVICE_ID_BUTTON_B);
    tap(steami->io.buttonMenu, 100);
    expectTap(STEAMI_ID_BUTTON_MENU);
    const struct {
        uint8_t pin;
        uint16_t source;
    } dpad[] = {{MCP23009_BTN_UP, DEVICE_ID_BUTTON_UP},
                {MCP23009_BTN_DOWN, DEVICE_ID_BUTTON_DOWN},
                {MCP23009_BTN_LEFT, DEVICE_ID_BUTTON_LEFT},
                {MCP23009_BTN_RIGHT, DEVICE_ID_BUTTON_RIGHT}};
    for (const auto& direction : dpad) {
        expander.press(direction.pin);
        advanceTime(100);
        expander.release(direction.pin);
        advanceTime(100);
        expectTap(direction.source);
    }
}

void test_a_button_held_sends_one_event() {
    SteamiButtonEvents events;
    events.startEvents();
    advanceTime(100);
    steami->io.buttonA.drive(0);
    advanceTime(1000);
    const auto sent = buttonEvents();
    TEST_ASSERT_EQUAL(1, sent.size());
    TEST_ASSERT_EQUAL(DEVICE_BUTTON_EVT_DOWN, sent[0].value);
}

// With a slow period, a release and a new press come together: in their order.
void test_a_release_then_a_press_between_two_looks() {
    SteamiButtonEvents events;
    events.startEvents(500);
    advanceTime(600);
    steami->io.buttonA.drive(0);
    advanceTime(500);
    buttonEvents();
    steami->io.buttonA.drive(1);
    advanceTime(50);
    steami->io.buttonA.drive(0);
    advanceTime(500);
    const auto sent = buttonEvents();
    TEST_ASSERT_EQUAL(2, sent.size());
    TEST_ASSERT_EQUAL(DEVICE_BUTTON_EVT_UP, sent[0].value);
    TEST_ASSERT_EQUAL(DEVICE_BUTTON_EVT_DOWN, sent[1].value);
}

void test_no_event_after_stop() {
    SteamiButtonEvents events;
    events.startEvents();
    advanceTime(100);
    events.stopEvents();
    buttonEvents();
    tap(steami->io.buttonA, 100);
    TEST_ASSERT_EQUAL(0, buttonEvents().size());
}

// ---------------------------------------------------------------- Fibers

// A read of the D-PAD sleeps 20 ms to leave the bounces out. A second fiber that comes just before
// its end waits for it: else it would take the bounce for a release and a new tap.
void test_a_bounce_counts_once_with_two_fibers() {
    SteamiButtons buttons;
    buttons.isPressed(SteamiButton::UP);
    advanceTime(30);
    expander.press(MCP23009_BTN_UP);
    int presses = 0;
    bool released = false;
    const auto look = [&] {
        presses += buttons.wasPressed(SteamiButton::UP) ? 1 : 0;
        released = buttons.wasReleased(SteamiButton::UP) || released;
    };
    const auto lookLater = [&] {
        steamiSleepMs(20);
        look();
    };
    const auto bounce = [&] {
        steamiSleepMs(2);
        expander.release(MCP23009_BTN_UP);
        steamiSleepMs(8);
        expander.press(MCP23009_BTN_UP);
    };
    FakeFibers::run({lookLater, look, bounce});
    TEST_ASSERT_EQUAL(1, presses);
    TEST_ASSERT_FALSE(released);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_begin_sets_the_pins_up);
    RUN_TEST(test_a_tap_between_two_calls_is_seen_on_the_right_button);
    RUN_TEST(test_the_dpad);
    RUN_TEST(test_without_the_expander_a_still_works);
    RUN_TEST(test_an_interrupt_after_the_object_is_harmless);
    RUN_TEST(test_the_events_of_the_seven_buttons);
    RUN_TEST(test_a_button_held_sends_one_event);
    RUN_TEST(test_a_release_then_a_press_between_two_looks);
    RUN_TEST(test_no_event_after_stop);
    RUN_TEST(test_a_bounce_counts_once_with_two_fibers);
    return UNITY_END();
}
