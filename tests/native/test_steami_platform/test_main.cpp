// SPDX-License-Identifier: GPL-3.0-or-later

// The platform header on the host: the target it names, and defaults a test may replace, here
// the unique ID.

#include <SteamiPlatform.h>
#include <string.h>
#include <unity.h>

#if !defined(STEAMI_TARGET_HOST) || defined(STEAMI_TARGET_STM32) || defined(STEAMI_TARGET_SIM)
#error "the native tests are the host target, and only that one"
#endif

void steamiUniqueId(uint8_t id[STEAMI_UNIQUE_ID_SIZE]) {
    for (size_t i = 0; i < STEAMI_UNIQUE_ID_SIZE; i++) {
        id[i] = static_cast<uint8_t>(0xA0 + i);
    }
}

void setUp() {}
void tearDown() {}

void test_a_test_replaces_the_unique_id(void) {
    uint8_t id[STEAMI_UNIQUE_ID_SIZE] = {};
    steamiUniqueId(id);
    TEST_ASSERT_EQUAL_HEX8(0xA0, id[0]);
    TEST_ASSERT_EQUAL_HEX8(0xAB, id[11]);
}

void test_the_host_has_no_cycle_counter_nor_entropy(void) {
    steamiEnableCycleCounter();
    TEST_ASSERT_EQUAL_UINT32(0, steamiCycleCounter());
    TEST_ASSERT_EQUAL_UINT32(0, steamiEntropy());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_a_test_replaces_the_unique_id);
    RUN_TEST(test_the_host_has_no_cycle_counter_nor_entropy);
    return UNITY_END();
}
