// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the RGB LED: the pins of steami.io, and toggle() without a read of the pin.

#include <STeaMi.h>
#include <SteamiLed.h>
#include <unity.h>

#include <memory>

static std::unique_ptr<codal::STeaMi> steami;

void setUp() {
    steami.reset();  // first: its end forgets the default device
    steami = std::make_unique<codal::STeaMi>();
    SteamiLed().off();
}
void tearDown() {}

static void expect(int red, int green, int blue) {
    TEST_ASSERT_EQUAL(red, steami->io.ledRed.level());
    TEST_ASSERT_EQUAL(green, steami->io.ledGreen.level());
    TEST_ASSERT_EQUAL(blue, steami->io.ledBlue.level());
}

void test_each_color_has_its_pin() {
    SteamiLed led;
    led.on(SteamiLed::RED);
    expect(1, 0, 0);
    led.on(SteamiLed::BLUE);
    expect(1, 0, 1);
    led.off(SteamiLed::RED);
    expect(0, 0, 1);
    led.on(SteamiLed::GREEN);
    expect(0, 1, 1);
    led.off();
    expect(0, 0, 0);
}

// A read would turn the pin into an input.
void test_toggle_does_not_read_the_pin() {
    SteamiLed led;
    led.toggle(SteamiLed::GREEN);
    expect(0, 1, 0);
    TEST_ASSERT_FALSE(steami->io.ledGreen.input);
    led.toggle(SteamiLed::GREEN);
    expect(0, 0, 0);
    TEST_ASSERT_FALSE(steami->io.ledGreen.input);
}

void test_two_objects_drive_the_same_led() {
    SteamiLed first;
    SteamiLed second;
    first.on(SteamiLed::RED);
    second.on(SteamiLed::BLUE);
    expect(1, 0, 1);
    second.toggle(SteamiLed::RED);
    expect(0, 0, 1);
}

void test_an_unknown_color_does_nothing() {
    SteamiLed led;
    led.on(static_cast<SteamiLed::Color>(3));
    led.toggle(static_cast<SteamiLed::Color>(3));
    expect(0, 0, 0);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_each_color_has_its_pin);
    RUN_TEST(test_toggle_does_not_read_the_pin);
    RUN_TEST(test_two_objects_drive_the_same_led);
    RUN_TEST(test_an_unknown_color_does_nothing);
    return UNITY_END();
}
