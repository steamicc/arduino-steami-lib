// SPDX-License-Identifier: GPL-3.0-or-later
// Reading the circular DMA ring of the Jacdac port.

#include <string.h>
#include <unity.h>

#include "JacdacRing.h"

static const uint8_t RING[8] = {10, 11, 12, 13, 14, 15, 16, 17};

void setUp() {}
void tearDown() {}

// The DMA counter goes down from the size of the ring: 8 free means nothing written.
static void test_nothing_new() {
    uint16_t tail = 0;
    uint8_t out[8];
    TEST_ASSERT_EQUAL_UINT(0, jacdacRingRead(RING, 8, 8, tail, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT(0, tail);
}

static void test_reads_up_to_the_dma() {
    uint16_t tail = 1;
    uint8_t out[8];
    TEST_ASSERT_EQUAL_UINT(3, jacdacRingRead(RING, 8, 4, tail, out, sizeof(out)));
    const uint8_t expected[] = {11, 12, 13};
    TEST_ASSERT_EQUAL_MEMORY(expected, out, 3);
    TEST_ASSERT_EQUAL_UINT(4, tail);
}

static void test_reads_across_the_end() {
    uint16_t tail = 6;
    uint8_t out[8];
    TEST_ASSERT_EQUAL_UINT(4, jacdacRingRead(RING, 8, 6, tail, out, sizeof(out)));
    const uint8_t expected[] = {16, 17, 10, 11};
    TEST_ASSERT_EQUAL_MEMORY(expected, out, 4);
    TEST_ASSERT_EQUAL_UINT(2, tail);
}

static void test_a_small_buffer_leaves_the_rest_for_the_next_read() {
    uint16_t tail = 0;
    uint8_t out[2];
    TEST_ASSERT_EQUAL_UINT(2, jacdacRingRead(RING, 8, 3, tail, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT(2, jacdacRingRead(RING, 8, 3, tail, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8(12, out[0]);
    TEST_ASSERT_EQUAL_UINT8(13, out[1]);
    TEST_ASSERT_EQUAL_UINT(4, tail);
}

// A counter read at 0, before the DMA reloads it, is the start of the ring.
static void test_counter_at_zero() {
    uint16_t tail = 7;
    uint8_t out[8];
    TEST_ASSERT_EQUAL_UINT(1, jacdacRingRead(RING, 8, 0, tail, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8(17, out[0]);
    TEST_ASSERT_EQUAL_UINT(0, tail);
}

// A limit of the ring: exactly one lap between two reads looks like nothing.
static void test_a_whole_lap_reads_as_nothing() {
    uint16_t tail = 3;
    uint8_t out[8];
    TEST_ASSERT_EQUAL_UINT(0, jacdacRingRead(RING, 8, 5, tail, out, sizeof(out)));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_nothing_new);
    RUN_TEST(test_reads_up_to_the_dma);
    RUN_TEST(test_reads_across_the_end);
    RUN_TEST(test_a_small_buffer_leaves_the_rest_for_the_next_read);
    RUN_TEST(test_counter_at_zero);
    RUN_TEST(test_a_whole_lap_reads_as_nothing);
    return UNITY_END();
}
