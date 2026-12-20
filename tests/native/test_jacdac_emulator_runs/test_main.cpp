// SPDX-License-Identifier: GPL-3.0-or-later
// Runs (level, duration in ticks) extracted from the samples of the Jacdac line.

#include <unity.h>

#include <vector>

#include "../../jacdac_emulator/LineRuns.cpp"

void setUp() {}
void tearDown() {}

void test_runs_of_one_call() {  // 0x80 = high, 0x00 = low
    RunExtractor ex;
    std::vector<Run> out;
    uint8_t s[] = {0x80, 0x80, 0x00, 0x00, 0x00, 0x80};
    ex.feed(s, sizeof s, out);
    TEST_ASSERT_EQUAL(2, out.size());  // the last run is still open
    TEST_ASSERT_EQUAL(1, out[0].level);
    TEST_ASSERT_EQUAL(2, out[0].ticks);
    TEST_ASSERT_EQUAL(0, out[1].level);
    TEST_ASSERT_EQUAL(3, out[1].ticks);
}

void test_run_carried_across_calls() {  // 3 low + 2 low in two calls = one 5-tick run
    RunExtractor ex;
    std::vector<Run> out;
    uint8_t a[] = {0x80, 0x00, 0x00, 0x00}, b[] = {0x00, 0x00, 0x80};
    ex.feed(a, sizeof a, out);
    ex.feed(b, sizeof b, out);
    TEST_ASSERT_EQUAL(2, out.size());
    TEST_ASSERT_EQUAL(5, out[1].ticks);
}

void test_other_bits_ignored() {  // only bit 7 is the line
    RunExtractor ex;
    std::vector<Run> out;
    uint8_t s[] = {0xff, 0x7f, 0x80, 0x00};
    ex.feed(s, sizeof s, out);
    TEST_ASSERT_EQUAL(3, out.size());
}

void test_long_runs_word_skip() {  // 10,000 high then 1 low: one run of 10,000
    RunExtractor ex;
    std::vector<Run> out;
    std::vector<uint8_t> s(10000, 0x80);
    s.push_back(0x00);
    s.push_back(0x80);
    ex.feed(s.data(), s.size(), out);
    TEST_ASSERT_EQUAL(2, out.size());
    TEST_ASSERT_EQUAL(10000, out[0].ticks);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_runs_of_one_call);
    RUN_TEST(test_run_carried_across_calls);
    RUN_TEST(test_other_bits_ignored);
    RUN_TEST(test_long_runs_word_skip);
    return UNITY_END();
}
