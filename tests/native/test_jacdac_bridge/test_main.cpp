// SPDX-License-Identifier: GPL-3.0-or-later
// The exchange buffer read by a web page, and what the bus puts in it.

#include <stddef.h>
#include <string.h>
#include <unity.h>

#include <vector>

#include "JacdacBridge.h"
#include "JacdacBus.h"
#include "fake_jacdac_line.h"

static JacdacBridge bridge;

void setUp() {
    memset(&bridge, 0xA5, sizeof(bridge));  // the memory may hold anything
    bridge.begin(49);
}
void tearDown() {}

static const Bytes MODULE = fakeJacdacHex("0102030405060708");

static Bytes frameOf(uint8_t value, size_t payload = 4) {
    return fakeJacdacFrame(MODULE, 0x00, 1, 0x1101, Bytes(payload, value));
}

static void log(const Bytes& frame) {
    bridge.log(frame.data(), frame.size());
}

// The page: the frame that waits, or nothing; it frees the place and raises the interrupt.
static Bytes take() {
    const uint32_t first = bridge.toHost[0];
    const uint8_t size = (first >> 16) & 0xFF;
    Bytes out;
    if (size != 0 && size != 0xFF) {
        for (size_t i = 0; i < 12u + size; i++) {
            out.push_back(static_cast<uint8_t>(bridge.toHost[i / 4] >> (8 * (i % 4))));
        }
    }
    if (size != 0) {
        bridge.toHost[0] = 0;
        bridge.next();
    }
    return out;
}

static void assertFrame(const Bytes& expected, const Bytes& got) {
    TEST_ASSERT_EQUAL_UINT(expected.size(), got.size());
    TEST_ASSERT_EQUAL_MEMORY(expected.data(), got.data(), expected.size());
}

static void test_layout_of_the_contract() {
    const uint8_t start[12] = {0x4A, 0x44, 0x6D, 0x78, 0xE9, 0xC0, 0xA6, 0xB0, 49, 0, 0, 0};
    TEST_ASSERT_EQUAL_MEMORY(start, &bridge, sizeof(start));
    TEST_ASSERT_EQUAL_UINT(12, offsetof(JacdacBridge, toHost));
    TEST_ASSERT_EQUAL_UINT(268, offsetof(JacdacBridge, toBoard));
    TEST_ASSERT_EQUAL_HEX32(0x00FF0000, bridge.toHost[0]);
    TEST_ASSERT_EQUAL_HEX32(0, bridge.toBoard[0]);
}

static void test_nothing_waits_when_nobody_listens() {
    log(frameOf(1));
    TEST_ASSERT_EQUAL_HEX32(0x00FF0000, bridge.toHost[0]);
    take();
    TEST_ASSERT_EQUAL_UINT(0, take().size());
}

static void test_a_frame_takes_the_free_place() {
    take();
    log(frameOf(7));
    assertFrame(frameOf(7), take());
    TEST_ASSERT_EQUAL_UINT(0, take().size());
}

static void test_frames_come_in_their_order() {
    take();
    for (uint8_t round = 0; round < 5; round++) {  // round the queue more than once
        for (uint8_t i = 0; i < 7; i++) {
            log(frameOf(round * 16 + i));
        }
        for (uint8_t i = 0; i < 7; i++) {
            assertFrame(frameOf(round * 16 + i), take());
        }
    }
}

static void test_a_full_queue_loses_the_new_ones() {
    take();
    for (uint8_t i = 0; i < 20; i++) {
        log(frameOf(i));
    }
    for (uint8_t i = 0; i < 11; i++) {  // one in the place, ten in the queue
        assertFrame(frameOf(i), take());
    }
    TEST_ASSERT_EQUAL_UINT(0, take().size());
}

static void test_the_shortest_and_the_longest_frames() {
    take();
    const Bytes shortest = fakeJacdacFrame(MODULE, 0x00, 1, 0x1101);
    const Bytes longest = frameOf(3, 236);
    TEST_ASSERT_EQUAL_UINT(16, shortest.size());
    TEST_ASSERT_EQUAL_UINT(252, longest.size());
    log(shortest);
    log(longest);
    assertFrame(shortest, take());
    assertFrame(longest, take());
}

static void test_a_wrong_size_is_left_out() {
    take();
    const Bytes frame = frameOf(1);
    bridge.log(frame.data(), frame.size() - 1);
    bridge.log(frame.data(), 12);
    TEST_ASSERT_EQUAL_UINT(0, take().size());
}

// A line that keeps what the bus tells it.
class ListeningLine : public FakeJacdacLine {
   public:
    std::vector<Bytes> frames;
    void heard(const uint8_t* frame, size_t n) override { frames.emplace_back(frame, frame + n); }
};

static size_t countOf(const std::vector<Bytes>& frames, const Bytes& wanted) {
    size_t n = 0;
    for (const Bytes& f : frames) {
        n += f == wanted;
    }
    return n;
}

static void test_the_bus_tells_each_frame_once_both_ways() {
    ListeningLine line;
    JacdacBus bus;
    FakeJacdacDevice slider("0102030405060708", {0x1f274746});
    slider.reg(0x101, {0x00, 0x80});
    bus.attach(line);
    line.plug(slider);
    bus.start();
    line.frames.clear();
    line.sent.clear();
    const JacdacDevice* d = bus.find(slider.id.data());
    TEST_ASSERT_NOT_NULL(d);
    uint8_t out[4];
    uint8_t len = sizeof(out);
    TEST_ASSERT_TRUE(bus.get(*d, 1, 0x101, out, len));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, countOf(line.frames, fakeJacdacFrame(slider.id, 0x01, 1, 0x1101)));
    TEST_ASSERT_EQUAL_UINT(
        1, countOf(line.frames, fakeJacdacFrame(slider.id, 0x00, 1, 0x1101, {0x00, 0x80})));
}

static void test_the_bus_does_not_tell_a_wrong_frame() {
    ListeningLine line;
    JacdacBus bus;
    bus.attach(line);
    bus.start();
    line.frames.clear();
    Bytes wrong = frameOf(1);
    wrong[14] ^= 1;
    line.inject(wrong);
    line.inject(frameOf(2));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, line.frames.size());
    assertFrame(frameOf(2), line.frames[0]);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_layout_of_the_contract);
    RUN_TEST(test_nothing_waits_when_nobody_listens);
    RUN_TEST(test_a_frame_takes_the_free_place);
    RUN_TEST(test_frames_come_in_their_order);
    RUN_TEST(test_a_full_queue_loses_the_new_ones);
    RUN_TEST(test_the_shortest_and_the_longest_frames);
    RUN_TEST(test_a_wrong_size_is_left_out);
    RUN_TEST(test_the_bus_tells_each_frame_once_both_ways);
    RUN_TEST(test_the_bus_does_not_tell_a_wrong_frame);
    return UNITY_END();
}
