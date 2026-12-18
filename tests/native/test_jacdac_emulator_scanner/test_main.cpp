// SPDX-License-Identifier: GPL-3.0-or-later
// Frame scanner of the Jacdac emulator, ported from the scanning tests of
// test_jacdac_emulator_wire_mock.py (micropython-steami-lib).

#include <unity.h>

#include <string>
#include <vector>

#include "../../jacdac_emulator/EmulatorCore.cpp"
#include "../../jacdac_emulator/FrameScanner.cpp"
#include "../../jacdac_emulator/Json.cpp"
#include "../../jacdac_emulator/ModuleModel.cpp"

static const uint8_t ID[8] = {0xee, 0x01, 0, 0, 0, 0, 0, 0x01};

void setUp() {}
void tearDown() {}

using Bytes = std::vector<uint8_t>;

// A get frame (flag 0x01, service 1, command 0x1101, no payload): 16 bytes.
static Bytes getFrame() {
    uint8_t buf[32];
    size_t n = jacdacPackFrame(buf, sizeof buf, ID, 0x01, 1, 0x1101, nullptr, 0);
    return Bytes(buf, buf + n);
}

static Bytes cat(std::initializer_list<Bytes> parts) {
    Bytes all;
    for (const Bytes& part : parts)
        all.insert(all.end(), part.begin(), part.end());
    return all;
}

static Bytes slice(const Bytes& b, size_t from, size_t to) {
    return Bytes(b.begin() + from, b.begin() + to);
}

static void feed(FrameScanner& scanner, Emulator& emu, const Bytes& data) {
    scanner.feed(data.data(), data.size(), emu, 0);
}

// The number after `"key": ` in the stats answer (stats also clears the counters).
static uint32_t statOf(const std::string& answer, const char* key) {
    size_t at = answer.find(std::string("\"") + key + "\": ");
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, answer.c_str());
    return static_cast<uint32_t>(std::stoul(answer.substr(at + strlen(key) + 4)));
}

// Plugged keycap emulator; stats are cleared by the first read.
struct Rig {
    Rig() {
        emu.execute("plug keycap", 0);
        emu.execute("stats", 0);
    }
    uint32_t frames = 0, badCrc = 0;
    void read() {
        std::string answer = emu.execute("stats", 0);
        frames = statOf(answer, "frames");
        badCrc = statOf(answer, "bad_crc");
    }
    Emulator emu;
    FrameScanner scanner;
};

static void test_one_frame_is_one_receive() {
    Rig rig;
    feed(rig.scanner, rig.emu, getFrame());
    rig.read();
    TEST_ASSERT_EQUAL_UINT32(1, rig.frames);
    TEST_ASSERT_EQUAL_UINT32(0, rig.badCrc);
}

static void test_healthy_traffic_counts_no_bad_frame() {
    Rig rig;
    Bytes good = getFrame(), zero{0};
    feed(rig.scanner, rig.emu, cat({zero, good, zero, good, zero, good, zero}));
    feed(rig.scanner, rig.emu, cat({zero, good}));
    rig.read();
    TEST_ASSERT_EQUAL_UINT32(4, rig.frames);
    TEST_ASSERT_EQUAL_UINT32(0, rig.badCrc);
}

static void test_two_frames_in_one_feed() {
    Rig rig;
    Bytes good = getFrame();
    feed(rig.scanner, rig.emu, cat({good, good}));
    rig.read();
    TEST_ASSERT_EQUAL_UINT32(2, rig.frames);
}

static void test_frame_split_across_two_feeds() {
    Rig rig;
    Bytes good = getFrame();
    feed(rig.scanner, rig.emu, slice(good, 0, 14));
    rig.read();
    TEST_ASSERT_EQUAL_UINT32(0, rig.frames);
    feed(rig.scanner, rig.emu, slice(good, 14, good.size()));
    rig.read();
    TEST_ASSERT_EQUAL_UINT32(1, rig.frames);
    TEST_ASSERT_EQUAL_UINT32(0, rig.badCrc);
}

static void test_partial_frame_is_not_counted_while_it_arrives() {
    Rig rig;
    Bytes good = getFrame(), zero{0};
    feed(rig.scanner, rig.emu, cat({zero, slice(good, 0, 14)}));
    feed(rig.scanner, rig.emu, cat({slice(good, 14, good.size()), zero, good}));
    rig.read();
    TEST_ASSERT_EQUAL_UINT32(2, rig.frames);
    TEST_ASSERT_EQUAL_UINT32(0, rig.badCrc);
}

static void test_break_bytes_count_nothing() {
    Rig rig;
    Bytes good = getFrame();
    feed(rig.scanner, rig.emu, Bytes(40, 0x00));
    feed(rig.scanner, rig.emu, cat({Bytes(5, 0x00), good, Bytes(30, 0x00), good}));
    rig.read();
    TEST_ASSERT_EQUAL_UINT32(2, rig.frames);
    TEST_ASSERT_EQUAL_UINT32(0, rig.badCrc);
}

static void test_garbage_is_counted_once_before_a_good_frame() {
    Rig rig;
    Bytes garbage;
    for (int i = 7; i < 60; i++)
        garbage.push_back(static_cast<uint8_t>(i));
    feed(rig.scanner, rig.emu, garbage);
    rig.read();
    TEST_ASSERT_EQUAL_UINT32(0, rig.badCrc);  // not judged before a good frame follows
    feed(rig.scanner, rig.emu, cat({Bytes{0}, getFrame()}));
    rig.read();
    TEST_ASSERT_EQUAL_UINT32(1, rig.badCrc);
    TEST_ASSERT_EQUAL_UINT32(1, rig.frames);
}

static void test_garbage_then_frame_split_across_two_feeds_counts_one_run() {
    Rig rig;
    Bytes good = getFrame();
    Bytes garbage(25, 0x55);
    feed(rig.scanner, rig.emu, cat({garbage, slice(good, 0, 9)}));
    feed(rig.scanner, rig.emu, slice(good, 9, good.size()));
    rig.read();
    TEST_ASSERT_EQUAL_UINT32(1, rig.frames);
    TEST_ASSERT_EQUAL_UINT32(1, rig.badCrc);
}

static void test_corrupted_frame_is_counted_once_and_not_answered() {
    Rig rig;
    Bytes good = getFrame(), broken = good;
    broken[8] ^= 0xFF;
    feed(rig.scanner, rig.emu, cat({Bytes{0}, broken, Bytes{0}}));
    rig.read();
    TEST_ASSERT_EQUAL_UINT32(0, rig.badCrc);  // not judged before a good frame follows
    TEST_ASSERT_EQUAL_UINT32(0, rig.frames);
    feed(rig.scanner, rig.emu, cat({Bytes{0}, good}));
    rig.read();
    TEST_ASSERT_EQUAL_UINT32(1, rig.badCrc);
    TEST_ASSERT_EQUAL_UINT32(1, rig.frames);  // only the good frame
}

static void test_noise_keeps_the_buffer_bounded() {
    Rig rig;
    Bytes noise;
    for (int i = 0; i < 3000; i++)
        noise.push_back(static_cast<uint8_t>(1 + i % 3));  // size byte 1..3: never a frame start
    for (int round = 0; round < 3; round++) {
        feed(rig.scanner, rig.emu, noise);
        TEST_ASSERT_TRUE(rig.scanner.buffered() <= FrameScanner::KEEP);
    }
    feed(rig.scanner, rig.emu, getFrame());
    rig.read();
    TEST_ASSERT_EQUAL_UINT32(1, rig.frames);
    TEST_ASSERT_EQUAL_UINT32(1, rig.badCrc);
}

static void test_a_possible_frame_start_is_kept_but_bounded() {
    Rig rig;
    Bytes pending(300, 0x04);  // every byte could start a 4-byte-packet frame
    feed(rig.scanner, rig.emu, pending);
    TEST_ASSERT_TRUE(rig.scanner.buffered() <= FrameScanner::KEEP);
    TEST_ASSERT_TRUE(rig.scanner.buffered() > 0);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_one_frame_is_one_receive);
    RUN_TEST(test_healthy_traffic_counts_no_bad_frame);
    RUN_TEST(test_two_frames_in_one_feed);
    RUN_TEST(test_frame_split_across_two_feeds);
    RUN_TEST(test_partial_frame_is_not_counted_while_it_arrives);
    RUN_TEST(test_break_bytes_count_nothing);
    RUN_TEST(test_garbage_is_counted_once_before_a_good_frame);
    RUN_TEST(test_garbage_then_frame_split_across_two_feeds_counts_one_run);
    RUN_TEST(test_corrupted_frame_is_counted_once_and_not_answered);
    RUN_TEST(test_noise_keeps_the_buffer_bounded);
    RUN_TEST(test_a_possible_frame_start_is_kept_but_bounded);
    return UNITY_END();
}
