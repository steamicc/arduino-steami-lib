// SPDX-License-Identifier: GPL-3.0-or-later
// Bench tests of the Jacdac library on a STeaMi with modules of the KittenBot kit A plugged into
// its Jacdac connector, counterparts of tests/test_jacdac_hardware.py (micropython-steami-lib).
// Nobody touches the modules during the run. A test whose module is not on the bench is ignored.
// The ring is always switched off.

#include <Arduino.h>
#include <SteamiJacdac.h>
#include <math.h>
#include <unity.h>

namespace {

constexpr uint32_t LIGHT_LEVEL = 0x17DC9A1C;
constexpr uint32_t LED = 0x1609D4F0;
constexpr uint32_t BUTTON = 0x1473A263;
constexpr uint32_t ROTARY = 0x10FA29C9;
constexpr uint32_t POTENTIOMETER = 0x1F274746;
constexpr uint32_t MAGNETIC_FIELD_LEVEL = 0x12FE180F;

bool onBench(uint32_t serviceClass, uint32_t without = 0) {
    for (size_t i = 0; i < Jacdac.deviceCount(); i++) {
        const JacdacDevice& d = Jacdac.device(i);
        if (d.index(serviceClass) >= 0 && (without == 0 || d.index(without) < 0)) {
            return true;
        }
    }
    return false;
}

#define REQUIRE_ON_BENCH(...)                               \
    do {                                                    \
        if (!onBench(__VA_ARGS__)) {                        \
            TEST_IGNORE_MESSAGE("module not on the bench"); \
        }                                                   \
    } while (0)

}  // namespace

void setUp() {}
void tearDown() {}

void test_discovery_finds_the_bench_modules() {
    Jacdac.printDevices(Serial);
    TEST_ASSERT_GREATER_THAN_UINT32(0, Jacdac.deviceCount());
}

void test_light_level() {
    REQUIRE_ON_BENCH(LIGHT_LEVEL);
    JacdacLightSensor sensor;
    const float level = sensor.lightLevel();
    TEST_ASSERT_FALSE(isnan(level));
    TEST_ASSERT_TRUE(level >= 0 && level <= 100);
}

void test_ring_pixels_fill_and_clear() {
    REQUIRE_ON_BENCH(LED);
    JacdacRgbRing ring;
    ring.fill(0, 0, 255);
    delay(500);
    TEST_ASSERT_TRUE(ring.isConnected());
    const int pixels = ring.numPixels();
    ring.clear();
    TEST_ASSERT_EQUAL_INT(8, pixels);
}

void test_keycap_button_at_rest() {
    REQUIRE_ON_BENCH(BUTTON, ROTARY);
    JacdacKeycapButton button;
    TEST_ASSERT_TRUE(button.isConnected());
    TEST_ASSERT_FALSE(button.isPressed());
    TEST_ASSERT_FALSE(button.wasPressed());
}

void test_rotary_button_at_rest() {
    REQUIRE_ON_BENCH(ROTARY);
    JacdacRotaryButton knob;
    TEST_ASSERT_TRUE(knob.isConnected());
    TEST_ASSERT_FALSE(isnan(knob.position()));
    TEST_ASSERT_FALSE(knob.isPressed());
}

void test_slider_position() {
    REQUIRE_ON_BENCH(POTENTIOMETER);
    JacdacSlider slider;
    const float position = slider.position();
    TEST_ASSERT_FALSE(isnan(position));
    TEST_ASSERT_TRUE(position >= 0 && position <= 100);
}

void test_magnet_sensor_without_magnet() {
    REQUIRE_ON_BENCH(MAGNETIC_FIELD_LEVEL);
    JacdacMagnetSensor sensor;
    const float strength = sensor.strength();
    TEST_ASSERT_FALSE(isnan(strength));
    TEST_ASSERT_TRUE(strength >= 0 && strength < 20);
    TEST_ASSERT_FALSE(sensor.isDetected());
}

void test_choose_gives_up_after_the_delay() {
    REQUIRE_ON_BENCH(BUTTON, ROTARY);
    JacdacKeycapButton button;
    TEST_ASSERT_FALSE(button.choose("nobody presses", 1500));
    TEST_ASSERT_FALSE(button.isConnected());
}

void test_bus_keeps_every_module_through_a_long_delay() {
    const size_t before = Jacdac.deviceCount();
    delay(5000);              // the DMA interrupts keep reading: no overrun, no module lost
    JacdacLightSensor probe;  // any public call polls the bus
    (void)probe.isConnected();
    TEST_ASSERT_EQUAL_UINT32(before, Jacdac.deviceCount());
}

void setup() {
    delay(2000);
    Serial.begin(115200);
    UNITY_BEGIN();
    RUN_TEST(test_discovery_finds_the_bench_modules);
    RUN_TEST(test_light_level);
    RUN_TEST(test_ring_pixels_fill_and_clear);
    RUN_TEST(test_keycap_button_at_rest);
    RUN_TEST(test_rotary_button_at_rest);
    RUN_TEST(test_slider_position);
    RUN_TEST(test_magnet_sensor_without_magnet);
    RUN_TEST(test_choose_gives_up_after_the_delay);
    RUN_TEST(test_bus_keeps_every_module_through_a_long_delay);
    UNITY_END();
}

void loop() {}
