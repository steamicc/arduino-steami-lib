// SPDX-License-Identifier: GPL-3.0-or-later

/*
 * Native tests for tests/shared/release_checks.h, the release guard of the on-board suites.
 *
 * The last four tests run two guarded tests through Unity, each followed by a test that checks
 * what happened: the guarded test of another release is reported as ignored on purpose.
 */

#include <Arduino.h>
#include <Wire.h>
#include <string.h>
#include <unity.h>

#include "SteamiBoard.h"
#include "release_checks.h"

// The release setUp() guards the current test with; UNKNOWN for no guard.
static SteamiRelease g_guard = SteamiRelease::UNKNOWN;
static bool g_guardedBodyRan = false;
// What boardIsRelease() answered in the last guarded tearDown(): -1 when none ran.
static int g_tearDownSawRelease = -1;

void setUp(void) {
    if (g_guard != SteamiRelease::UNKNOWN) {
        ignoreTestUnlessRelease(g_guard);
    }
}

void tearDown(void) {
    if (g_guard != SteamiRelease::UNKNOWN) {
        g_tearDownSawRelease = boardIsRelease(g_guard) ? 1 : 0;
    }
}

static void test_v1ab_suites_run_on_every_v1a_or_v1b(void) {
    TEST_ASSERT_TRUE(steamiReleaseMatches(SteamiRelease::V1AB, SteamiRelease::V1A));
    TEST_ASSERT_TRUE(steamiReleaseMatches(SteamiRelease::V1AB, SteamiRelease::V1B));
    TEST_ASSERT_TRUE(steamiReleaseMatches(SteamiRelease::V1AB, SteamiRelease::V1AB));
    TEST_ASSERT_FALSE(steamiReleaseMatches(SteamiRelease::V1AB, SteamiRelease::V1C));
    TEST_ASSERT_FALSE(steamiReleaseMatches(SteamiRelease::V1AB, SteamiRelease::UNKNOWN));
}

static void test_v1c_suites_run_on_a_v1c_only(void) {
    TEST_ASSERT_TRUE(steamiReleaseMatches(SteamiRelease::V1C, SteamiRelease::V1C));
    TEST_ASSERT_FALSE(steamiReleaseMatches(SteamiRelease::V1C, SteamiRelease::V1A));
    TEST_ASSERT_FALSE(steamiReleaseMatches(SteamiRelease::V1C, SteamiRelease::V1B));
    TEST_ASSERT_FALSE(steamiReleaseMatches(SteamiRelease::V1C, SteamiRelease::V1AB));
    TEST_ASSERT_FALSE(steamiReleaseMatches(SteamiRelease::V1C, SteamiRelease::UNKNOWN));
}

static void test_a_probed_v1ab_runs_only_the_suites_of_both(void) {
    TEST_ASSERT_FALSE(steamiReleaseMatches(SteamiRelease::V1A, SteamiRelease::V1AB));
    TEST_ASSERT_FALSE(steamiReleaseMatches(SteamiRelease::V1B, SteamiRelease::V1AB));
    TEST_ASSERT_TRUE(steamiReleaseMatches(SteamiRelease::V1A, SteamiRelease::V1A));
    TEST_ASSERT_TRUE(steamiReleaseMatches(SteamiRelease::V1B, SteamiRelease::V1B));
    TEST_ASSERT_FALSE(steamiReleaseMatches(SteamiRelease::V1A, SteamiRelease::V1B));
    TEST_ASSERT_FALSE(steamiReleaseMatches(SteamiRelease::V1B, SteamiRelease::V1A));
}

static void test_skip_reason_names_both_releases(void) {
    char out[160];
    TEST_ASSERT_NULL(
        steamiReleaseSkipReason(SteamiRelease::V1AB, SteamiRelease::V1B, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING(
        "needs a STeaMi V1a or V1b, this board is a V1c",
        steamiReleaseSkipReason(SteamiRelease::V1AB, SteamiRelease::V1C, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING(
        "needs a STeaMi V1c, this board is a V1a or V1b",
        steamiReleaseSkipReason(SteamiRelease::V1C, SteamiRelease::V1AB, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING(
        "needs a STeaMi V1a, this board is a V1a or V1b (probing cannot tell them apart: "
        "build with -DSTEAMI_BOARD_V1A or -DSTEAMI_BOARD_V1B)",
        steamiReleaseSkipReason(SteamiRelease::V1A, SteamiRelease::V1AB, out, sizeof(out)));
    const char* unknown =
        steamiReleaseSkipReason(SteamiRelease::V1C, SteamiRelease::UNKNOWN, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(unknown);
    TEST_ASSERT_NOT_NULL(strstr(unknown, "board release is unknown"));
    TEST_ASSERT_NOT_NULL(strstr(unknown, "-DSTEAMI_BOARD_V1C"));
}

static void test_board_is_release_follows_the_forced_release(void) {
    TEST_ASSERT_TRUE(boardIsRelease(SteamiRelease::V1C));
    TEST_ASSERT_FALSE(boardIsRelease(SteamiRelease::V1AB));
}

// Guarded by setUp() with V1C on a V1c: runs.
static void guarded_test_on_its_release(void) {
    g_guardedBodyRan = true;
}

// Guarded by setUp() with V1AB on a V1c: reported as ignored, its body never runs.
static void guarded_test_on_another_release(void) {
    g_guardedBodyRan = true;
    TEST_FAIL_MESSAGE("the body of a test ignored by its release ran");
}

static void test_the_guard_ran_the_test_of_its_release(void) {
    TEST_ASSERT_TRUE(g_guardedBodyRan);
    TEST_ASSERT_EQUAL_INT(1, g_tearDownSawRelease);
    TEST_ASSERT_EQUAL(0, Unity.TestIgnores);
    g_guardedBodyRan = false;
    g_tearDownSawRelease = -1;
}

static void test_the_guard_ignored_the_test_of_another_release(void) {
    TEST_ASSERT_FALSE(g_guardedBodyRan);
    TEST_ASSERT_EQUAL_INT(0, g_tearDownSawRelease);  // tearDown() still ran
    TEST_ASSERT_EQUAL(1, Unity.TestIgnores);
}

int main(int, char**) {
    Wire = TwoWire();
    Steami.begin(SteamiRelease::V1C);  // forced: no I2C traffic

    UNITY_BEGIN();
    RUN_TEST(test_v1ab_suites_run_on_every_v1a_or_v1b);
    RUN_TEST(test_v1c_suites_run_on_a_v1c_only);
    RUN_TEST(test_a_probed_v1ab_runs_only_the_suites_of_both);
    RUN_TEST(test_skip_reason_names_both_releases);
    RUN_TEST(test_board_is_release_follows_the_forced_release);

    g_guard = SteamiRelease::V1C;
    RUN_TEST(guarded_test_on_its_release);
    g_guard = SteamiRelease::UNKNOWN;
    RUN_TEST(test_the_guard_ran_the_test_of_its_release);

    g_guard = SteamiRelease::V1AB;
    RUN_TEST(guarded_test_on_another_release);  // reported as IGNORED on purpose
    g_guard = SteamiRelease::UNKNOWN;
    RUN_TEST(test_the_guard_ignored_the_test_of_another_release);
    return UNITY_END();
}
