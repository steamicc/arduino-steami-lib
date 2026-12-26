// SPDX-License-Identifier: GPL-3.0-or-later

// The platform header on a STeaMi: the unique ID of the chip, the cycle counter, the entropy and
// the interrupt mask.

#include <Arduino.h>
#include <SteamiPlatform.h>
#include <string.h>
#include <unity.h>

void setUp() {}
void tearDown() {}

void test_unique_id_is_the_one_of_the_chip(void) {
    uint8_t id[STEAMI_UNIQUE_ID_SIZE] = {};
    steamiUniqueId(id);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(reinterpret_cast<const uint8_t*>(UID_BASE), id, sizeof(id));
}

void test_cycle_counter_follows_the_core_clock(void) {
    steamiEnableCycleCounter();
    const uint32_t start = steamiCycleCounter();
    delayMicroseconds(1000);
    const uint32_t cycles = steamiCycleCounter() - start;
    TEST_ASSERT_UINT32_WITHIN(SystemCoreClock / 10000, SystemCoreClock / 1000, cycles);
}

void test_entropy_changes(void) {
    const uint32_t first = steamiEntropy();
    delayMicroseconds(50);
    TEST_ASSERT_NOT_EQUAL_UINT32(first, steamiEntropy());
}

void test_interrupt_guard_nests(void) {
    uint32_t inside = 0, between = 0;
    {
        SteamiInterruptGuard outer;
        {
            SteamiInterruptGuard inner;
            inside = __get_PRIMASK();
        }
        between = __get_PRIMASK();
    }
    TEST_ASSERT_EQUAL_UINT32(1, inside);
    TEST_ASSERT_EQUAL_UINT32(1, between);
    TEST_ASSERT_EQUAL_UINT32(0, __get_PRIMASK());
}

void setup() {
    delay(2000);
    Serial.begin(115200);
    UNITY_BEGIN();
    RUN_TEST(test_unique_id_is_the_one_of_the_chip);
    RUN_TEST(test_cycle_counter_follows_the_core_clock);
    RUN_TEST(test_entropy_changes);
    RUN_TEST(test_interrupt_guard_nests);
    UNITY_END();
}

void loop() {}
