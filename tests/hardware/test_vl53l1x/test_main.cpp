// SPDX-License-Identifier: GPL-3.0-or-later

#include <Arduino.h>
#include <SteamiBoard.h>
#include <SteamiVL53L1X.h>
#include <unity.h>

#include "driver_checks.h"

SteamiVL53L1X sensor(Steami.wire());

void setUp(void) {
    sensor.begin();
}

void tearDown(void) {}

void test_vl53l1x_begin() {
    check_begin(sensor);
}

void test_vl53l1x_device_id(void) {
    check_who_am_i(sensor, VL53L1X_DEVICE_ID);
}

void test_vl53l1x_read_plausible_distance(void) {
    check_read_plausible(sensor, &SteamiVL53L1X::distanceMm, (uint16_t)1, (uint16_t)4000);
}

void test_vl53l1x_set_fast_gives_more_than_20_measures_per_second(void) {
    TEST_ASSERT_TRUE(sensor.setFast());
    sensor.distanceMm();
    const uint32_t start = millis();
    for (int i = 0; i < 50; i++) {
        sensor.distanceMm();
    }
    const uint32_t elapsed = millis() - start;
    TEST_ASSERT_UINT32_WITHIN(360, 2020, elapsed);  // 21 to 30 measures per second
}

void setup() {
    delay(2000);

    UNITY_BEGIN();
    RUN_TEST(test_vl53l1x_begin);
    RUN_TEST(test_vl53l1x_device_id);
    RUN_TEST(test_vl53l1x_read_plausible_distance);
    RUN_TEST(test_vl53l1x_set_fast_gives_more_than_20_measures_per_second);
    UNITY_END();
}

void loop() {}
