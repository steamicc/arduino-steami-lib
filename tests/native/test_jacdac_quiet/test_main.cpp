// SPDX-License-Identifier: GPL-3.0-or-later
// The window of silence the Jacdac port asks for before it sends a frame.

#include <unity.h>

#include <utility>
#include <vector>

#include "JacdacQuiet.h"

namespace {

constexpr uint32_t WINDOW = 100;

// A line told by its timeline, in microseconds: when it is low, when each byte is complete, and
// when a handler of the sketch runs (the look sees nothing meanwhile).
struct ScriptedLine {
    uint32_t clock = 1000;
    uint32_t step = 1;                                    // what one look costs
    std::vector<std::pair<uint32_t, uint32_t>> lowSpans;  // [from, to)
    std::vector<uint32_t> bytesAt;                        // a byte is complete at each of them
    uint32_t handlerAt = 0;                               // a handler takes the CPU there
    uint32_t handlerUs = 0;                               // for this long
    size_t counter = 512;                                 // the DMA counter before any byte
    int looks = 0;

    uint32_t now() {
        clock += step;
        if (handlerUs != 0 && static_cast<int32_t>(clock - handlerAt) >= 0) {
            clock += handlerUs;
            handlerUs = 0;
        }
        return clock;
    }

    bool low() {
        looks++;
        for (const auto& span : lowSpans) {
            if (clock - span.first < span.second - span.first) {
                return true;
            }
        }
        return false;
    }

    size_t received() const {
        size_t left = counter;
        for (uint32_t at : bytesAt) {
            if (static_cast<int32_t>(clock - at) >= 0) {
                left = left == 1 ? 512 : left - 1;  // the DMA reloads it at the end of the ring
            }
        }
        return left;
    }

    /// A byte of 10 us whose start bit falls at `at`; only its start bit is low (0xFF).
    void byteAt(uint32_t at) {
        lowSpans.emplace_back(at, at + 1);
        bytesAt.push_back(at + 10);
    }
};

}  // namespace

void setUp() {}
void tearDown() {}

static void test_a_silent_line_is_quiet_after_the_window() {
    ScriptedLine line;
    const uint32_t t0 = line.clock;
    TEST_ASSERT_TRUE(jacdacLineQuiet(line, WINDOW));
    TEST_ASSERT_UINT32_WITHIN(3, WINDOW + 2, line.clock - t0);
}

// The start gap of the specification: the first byte of a module comes 89 us after its start
// pulse, which ended just before the look.
static void test_a_byte_at_the_end_of_the_longest_start_gap_is_seen() {
    ScriptedLine line;
    line.byteAt(line.clock + 89);
    const uint32_t t0 = line.clock;
    TEST_ASSERT_FALSE(jacdacLineQuiet(line, WINDOW));
    TEST_ASSERT_UINT32_WITHIN(3, 89, line.clock - t0);  // told at once, not after the window
}

static void test_a_start_pulse_alone_is_seen() {
    ScriptedLine line;
    line.lowSpans.emplace_back(line.clock + 40, line.clock + 52);
    TEST_ASSERT_FALSE(jacdacLineQuiet(line, WINDOW));
}

// A handler of the sketch runs across a byte: no low level is seen, the DMA counter moved.
static void test_a_byte_received_while_a_handler_ran_is_seen() {
    ScriptedLine line;
    line.byteAt(line.clock + 30);
    line.handlerAt = line.clock + 20;
    line.handlerUs = 150;
    TEST_ASSERT_FALSE(jacdacLineQuiet(line, WINDOW));
}

// The handler returns after the window, in the middle of a byte: one more look at the level.
static void test_a_line_low_when_the_window_ends_is_seen() {
    ScriptedLine line;
    line.lowSpans.emplace_back(line.clock + 165, line.clock + 175);
    line.handlerAt = line.clock + 20;
    line.handlerUs = 150;
    TEST_ASSERT_FALSE(jacdacLineQuiet(line, WINDOW));
}

// A handler alone, with nothing on the line, does not hold the frame.
static void test_a_handler_on_a_silent_line_changes_nothing() {
    ScriptedLine line;
    line.handlerAt = line.clock + 20;
    line.handlerUs = 150;
    TEST_ASSERT_TRUE(jacdacLineQuiet(line, WINDOW));
}

static void test_the_dma_counter_may_wrap_during_the_window() {
    ScriptedLine line;
    line.counter = 1;  // the next byte is the last of the ring
    line.byteAt(line.clock + 30);
    line.handlerAt = line.clock + 20;
    line.handlerUs = 150;
    TEST_ASSERT_FALSE(jacdacLineQuiet(line, WINDOW));
}

static void test_the_window_holds_across_the_wrap_of_the_clock() {
    ScriptedLine line;
    line.clock = 0xFFFFFFD0;  // 48 us before the wrap
    TEST_ASSERT_TRUE(jacdacLineQuiet(line, WINDOW));
    TEST_ASSERT_UINT32_WITHIN(3, WINDOW + 2, line.clock - 0xFFFFFFD0);
    ScriptedLine late;
    late.clock = 0xFFFFFFD0;
    late.byteAt(late.clock + 89);  // after the wrap
    TEST_ASSERT_FALSE(jacdacLineQuiet(late, WINDOW));
}

// The level is looked at often enough to see a start bit of 10 us, even at 4 us per look.
static void test_a_slow_look_still_sees_a_start_bit() {
    ScriptedLine line;
    line.step = 4;
    line.lowSpans.emplace_back(line.clock + 61, line.clock + 71);
    TEST_ASSERT_FALSE(jacdacLineQuiet(line, WINDOW));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_a_silent_line_is_quiet_after_the_window);
    RUN_TEST(test_a_byte_at_the_end_of_the_longest_start_gap_is_seen);
    RUN_TEST(test_a_start_pulse_alone_is_seen);
    RUN_TEST(test_a_byte_received_while_a_handler_ran_is_seen);
    RUN_TEST(test_a_line_low_when_the_window_ends_is_seen);
    RUN_TEST(test_a_handler_on_a_silent_line_changes_nothing);
    RUN_TEST(test_the_dma_counter_may_wrap_during_the_window);
    RUN_TEST(test_the_window_holds_across_the_wrap_of_the_clock);
    RUN_TEST(test_a_slow_look_still_sees_a_start_bit);
    return UNITY_END();
}
