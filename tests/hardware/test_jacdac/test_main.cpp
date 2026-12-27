// SPDX-License-Identifier: GPL-3.0-or-later
// Bench tests of the Jacdac library on a STeaMi with modules of the KittenBot kits A and B, or of
// the Climate Action Kit, plugged into its Jacdac connector, counterparts of
// tests/test_jacdac_hardware.py (micropython-steami-lib). Nobody touches the modules during the
// run. A test whose module is not on the bench is ignored. The ring is always switched off. The
// room is lit, and an obstacle stands in front of the Sonar Sensor.

#include <Arduino.h>
#include <SteamiJacdac.h>
#include <math.h>
#include <unity.h>

#include "climate_kit.h"

namespace {

constexpr uint32_t LIGHT_LEVEL = 0x17DC9A1C;
constexpr uint32_t REFLECTED_LIGHT = 0x126C4CB2;
constexpr uint32_t LED = 0x1609D4F0;
constexpr uint32_t BUTTON = 0x1473A263;
constexpr uint32_t ROTARY = 0x10FA29C9;
constexpr uint32_t POTENTIOMETER = 0x1F274746;
constexpr uint32_t MAGNETIC_FIELD_LEVEL = 0x12FE180F;
constexpr uint32_t TEMPERATURE = 0x1421BAC7;
constexpr uint32_t ACCELEROMETER = 0x1F140409;
constexpr uint32_t RELAY = 0x183FE656;
constexpr uint32_t VIBRATION_MOTOR = 0x183FC4A2;
constexpr uint32_t SERVO = 0x12FC9103;
constexpr uint32_t LED_STRIP = 0x126F00E0;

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

// Longest time between two calls of a timer interrupt, in microseconds.
constexpr uint32_t TICK_US = 100;
volatile uint32_t lastTick = 0;
volatile uint32_t longestTick = 0;

void onTick() {
    const uint32_t now = micros();
    if (lastTick != 0 && now - lastTick > longestTick) {
        longestTick = now - lastTick;
    }
    lastTick = now;
}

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

void test_env_sensor() {
    REQUIRE_ON_BENCH(TEMPERATURE);
    JacdacEnvSensor sensor;
    const float temperature = sensor.temperature();
    const float humidity = sensor.humidity();
    TEST_ASSERT_TRUE(temperature > 5 && temperature < 45);
    TEST_ASSERT_TRUE(humidity > 5 && humidity < 95);
}

void test_accelerometer_at_rest() {
    REQUIRE_ON_BENCH(ACCELEROMETER);
    JacdacAccelerometer sensor;
    TEST_ASSERT_FLOAT_WITHIN(0.2f, 1.0f, sensor.strength());  // only gravity
}

void test_relay_closes_and_opens() {
    REQUIRE_ON_BENCH(RELAY);
    JacdacRelay relay;
    relay.on();
    delay(200);
    const bool closed = relay.isOn();
    relay.off();
    delay(200);
    TEST_ASSERT_TRUE(closed);
    TEST_ASSERT_FALSE(relay.isOn());
}

void test_haptic_vibrates() {  // the vibration itself is for the tester to feel
    REQUIRE_ON_BENCH(VIBRATION_MOTOR);
    JacdacHaptic haptic;
    haptic.vibrate(400);
    delay(1000);
    TEST_ASSERT_TRUE(haptic.isConnected());
}

void test_servo_outputs() {  // the movement itself is for the tester to see
    REQUIRE_ON_BENCH(SERVO);
    JacdacServo first(0, 1);
    JacdacServo second(0, 2);
    for (float angle : {0.0f, 90.0f}) {
        first.setAngle(angle);
        second.setAngle(angle);
        delay(800);
    }
    TEST_ASSERT_TRUE(first.isConnected() && second.isConnected());
    TEST_ASSERT_EQUAL_STRING(first.deviceId().c_str(), second.deviceId().c_str());
}

void test_strip_fill_and_clear() {
    REQUIRE_ON_BENCH(LED_STRIP);
    JacdacRgbStrip strip;
    strip.fill(0, 0, 255);
    delay(500);
    const int pixels = strip.numPixels();
    strip.clear();
    TEST_ASSERT_GREATER_THAN_INT(0, pixels);
}

void test_power_module_status() {
    REQUIRE_ON_BENCH(JACDAC_POWER_CLASS);
    TEST_ASSERT_EQUAL_STRING("POWERING", JacdacPowerModule().status().c_str());
}

void expectPlausible(const BenchReading& r) {
    if (!r.present) {
        TEST_IGNORE_MESSAGE("module not on the bench");
    }
    const String value(r.value);
    TEST_ASSERT_TRUE_MESSAGE(r.plausible, value.c_str());
}

void test_moisture() {
    expectPlausible(benchMoisture());
}

void test_ph_sensor() {
    expectPlausible(benchPh());
}

void test_solar_sensor() {  // in a lit room
    expectPlausible(benchSolar());
}

void test_sonar_sensor() {  // with an obstacle in front
    expectPlausible(benchSonar());
}

void test_line_sensor() {
    REQUIRE_ON_BENCH(REFLECTED_LIGHT);
    const JacdacLineSpots light = JacdacLineSensor().read();
    for (float spot : {light.spot1, light.spot2, light.spot3}) {
        TEST_ASSERT_TRUE(spot >= 0 && spot <= 100);
    }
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

// tone() toggles the buzzer from a timer interrupt: a late interrupt is a click. Needs no module.
void test_sending_does_not_hold_the_other_interrupts() {
    HardwareTimer timer(TIM16);  // TIM17 belongs to tone()
    timer.setOverflow(TICK_US, MICROSEC_FORMAT);
    timer.attachInterrupt(onTick);
    timer.resume();
    for (int i = 0; i < 100; i++) {
        Jacdac.broadcast(0, 0);  // the 16-byte announce request
        delay(5);
    }
    timer.pause();
    timer.detachInterrupt();
    char text[48];
    snprintf(text, sizeof(text), "longest wait: %lu us", static_cast<unsigned long>(longestTick));
    TEST_MESSAGE(text);
    TEST_ASSERT_LESS_THAN_UINT32(TICK_US + 50, longestTick);  // 240 us more with them held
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
    RUN_TEST(test_env_sensor);
    RUN_TEST(test_accelerometer_at_rest);
    RUN_TEST(test_relay_closes_and_opens);
    RUN_TEST(test_haptic_vibrates);
    RUN_TEST(test_servo_outputs);
    RUN_TEST(test_strip_fill_and_clear);
    RUN_TEST(test_power_module_status);
    RUN_TEST(test_moisture);
    RUN_TEST(test_ph_sensor);
    RUN_TEST(test_solar_sensor);
    RUN_TEST(test_sonar_sensor);
    RUN_TEST(test_line_sensor);
    RUN_TEST(test_choose_gives_up_after_the_delay);
    RUN_TEST(test_bus_keeps_every_module_through_a_long_delay);
    RUN_TEST(test_sending_does_not_hold_the_other_interrupts);
    UNITY_END();
}

void loop() {}
