// SPDX-License-Identifier: GPL-3.0-or-later

#define STEAMI_NO_BOOT_EYES
#include <unity.h>

#include "SteamiBoot.h"

int steamiNoBootSecondUnit();

void setUp(void) {}
void tearDown(void) {}

static void test_macro_disables_boot_eyes_before_main(void) {
    TEST_ASSERT_EQUAL_INT(1, steamiNoBootSecondUnit());
    TEST_ASSERT_TRUE(steamiBootEyesDisabled());
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_macro_disables_boot_eyes_before_main);
    return UNITY_END();
}
