// SPDX-License-Identifier: GPL-3.0-or-later
// Jacdac frame codec, ported from test_jacdac_frames_mock.py (micropython-steami-lib).

#include <string.h>
#include <unity.h>

#include <vector>

#include "JacdacFrame.h"
#include "SteamiJacdac_const.h"
#include "jacdac_bench_frames.h"

void setUp() {}
void tearDown() {}

static void test_crc_of_bench_announces() {
    for (const char* hex : {JACDAC_BENCH_RING, JACDAC_BENCH_LIGHT}) {
        std::vector<uint8_t> frame = jacdacHex(hex);
        TEST_ASSERT_EQUAL_HEX16(frame[0] | frame[1] << 8,
                                jacdacCrc16(frame.data(), 2, frame.size()));
    }
}

// The definition of the CRC (CRC-16/CCITT, first value 0xFFFF), one bit at a time.
static uint16_t crcBitByBit(const uint8_t* buf, size_t n) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < n; i++) {
        crc ^= static_cast<uint16_t>(buf[i] << 8);
        for (int bit = 0; bit < 8; bit++) {
            crc = static_cast<uint16_t>((crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1);
        }
    }
    return crc;
}

static void test_crc_of_the_reference_text() {
    const uint8_t text[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    TEST_ASSERT_EQUAL_HEX16(0x29B1, jacdacCrc16(text, 0, sizeof(text)));
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, jacdacCrc16(text, 3, 3));  // no byte
}

static void test_crc_of_every_byte_value() {
    for (int first = 0; first < 256; first++) {
        const uint8_t pair[] = {static_cast<uint8_t>(first), static_cast<uint8_t>(255 - first)};
        TEST_ASSERT_EQUAL_HEX16(crcBitByBit(pair, 2), jacdacCrc16(pair, 0, 2));
    }
}

static void test_frame_end_finds_frames_in_noise() {
    std::vector<uint8_t> buf = {0x00, 0xFF};
    std::vector<uint8_t> ring = jacdacHex(JACDAC_BENCH_RING);
    std::vector<uint8_t> light = jacdacHex(JACDAC_BENCH_LIGHT);
    buf.insert(buf.end(), ring.begin(), ring.end());
    buf.push_back(0x00);
    buf.insert(buf.end(), light.begin(), light.end());
    TEST_ASSERT_EQUAL_INT(2 + 24, jacdacFrameEnd(buf.data(), 2, buf.size()));
    TEST_ASSERT_EQUAL_INT(-1, jacdacFrameEnd(buf.data(), 0, buf.size()));
    TEST_ASSERT_EQUAL_INT(-1, jacdacFrameEnd(buf.data(), 27, buf.size() - 1));  // cut by n
    TEST_ASSERT_EQUAL_INT(buf.size(), jacdacFrameEnd(buf.data(), 27, buf.size()));
}

static void test_frame_end_rejects_a_flipped_byte() {
    std::vector<uint8_t> frame = jacdacHex(JACDAC_BENCH_RING);
    frame[20] ^= 0x01;
    TEST_ASSERT_EQUAL_INT(-1, jacdacFrameEnd(frame.data(), 0, frame.size()));
}

// The size byte can say up to 255, the norm stops at 240: a longer frame is not a frame, even
// with a right CRC (the bus copies a reply into a buffer of 240 bytes).
static void test_frame_end_rejects_a_frame_longer_than_the_norm() {
    for (const int size : {240, 244, 252}) {
        std::vector<uint8_t> frame(JACDAC_HEADER_SIZE + size, 0x5A);
        frame[2] = static_cast<uint8_t>(size);
        const uint16_t crc = jacdacCrc16(frame.data(), 2, frame.size());
        frame[0] = static_cast<uint8_t>(crc & 0xFF);
        frame[1] = static_cast<uint8_t>(crc >> 8);
        const int expected = size <= JACDAC_MAX_SIZE ? static_cast<int>(frame.size()) : -1;
        TEST_ASSERT_EQUAL_INT(expected, jacdacFrameEnd(frame.data(), 0, frame.size()));
    }
}

static void test_next_packet_decodes_announce() {
    std::vector<uint8_t> frame = jacdacHex(JACDAC_BENCH_RING);
    std::vector<uint8_t> id = jacdacHex("943aa9036cc36b98");
    std::vector<uint8_t> payload = jacdacHex("3f070200f0d40916");
    size_t pos = 12;
    JacdacPacket p;
    TEST_ASSERT_TRUE(jacdacNextPacket(frame.data(), 0, frame.size(), pos, p));
    TEST_ASSERT_EQUAL_UINT8(0, p.flags);
    TEST_ASSERT_EQUAL_MEMORY(id.data(), p.deviceId, 8);
    TEST_ASSERT_EQUAL_UINT8(0, p.serviceIndex);
    TEST_ASSERT_EQUAL_HEX16(0, p.command);
    TEST_ASSERT_EQUAL_UINT8(8, p.len);
    TEST_ASSERT_EQUAL_MEMORY(payload.data(), p.payload, 8);
    TEST_ASSERT_FALSE(jacdacNextPacket(frame.data(), 0, frame.size(), pos, p));
}

// A frame of the device 943a… whose data bytes are `body`, with the right CRC: the packets are
// written by hand, a size byte may lie.
static std::vector<uint8_t> frameOf(const std::vector<uint8_t>& body) {
    std::vector<uint8_t> frame = {0, 0, static_cast<uint8_t>(body.size()), 0};
    const std::vector<uint8_t> id = jacdacHex("943aa9036cc36b98");
    frame.insert(frame.end(), id.begin(), id.end());
    frame.insert(frame.end(), body.begin(), body.end());
    const uint16_t crc = jacdacCrc16(frame.data(), 2, frame.size());
    frame[0] = static_cast<uint8_t>(crc & 0xFF);
    frame[1] = static_cast<uint8_t>(crc >> 8);
    return frame;
}

// A packet that says more bytes than its frame holds is not a packet (jacdac-ts,
// frameToPackets): nothing is read past the frame, nothing is cut to it.
// Twin: test_packet_longer_than_its_frame_is_dropped_mock (its iter_packets line).
static void test_next_packet_drops_a_packet_longer_than_its_frame() {
    // 8 bytes said, 4 bytes there.
    std::vector<uint8_t> frame = frameOf({0x08, 0x01, 0x01, 0x11, 0xA1, 0xA2, 0xA3, 0xA4});
    TEST_ASSERT_EQUAL_INT(frame.size(), jacdacFrameEnd(frame.data(), 0, frame.size()));
    size_t pos = 12;
    JacdacPacket p;
    TEST_ASSERT_FALSE(jacdacNextPacket(frame.data(), 0, frame.size(), pos, p));
}

// The packets before it in the same frame are read; it and what follows are not.
// Twin: test_packet_longer_than_its_frame_ends_the_frame_mock (its iter_packets line).
static void test_next_packet_stops_at_a_packet_longer_than_its_frame() {
    std::vector<uint8_t> body = {0x02, 0x01, 0x01, 0x11, 0x10, 0x20, 0x00, 0x00};  // a reading
    const std::vector<uint8_t> tooLong = {0xC8, 0x02, 0x01, 0x11, 0xB1, 0xB2, 0xB3, 0xB4};
    body.insert(body.end(), tooLong.begin(), tooLong.end());  // 200 bytes said, 4 there
    std::vector<uint8_t> frame = frameOf(body);
    TEST_ASSERT_EQUAL_INT(frame.size(), jacdacFrameEnd(frame.data(), 0, frame.size()));
    size_t pos = 12;
    JacdacPacket p;
    TEST_ASSERT_TRUE(jacdacNextPacket(frame.data(), 0, frame.size(), pos, p));
    TEST_ASSERT_EQUAL_UINT8(1, p.serviceIndex);
    TEST_ASSERT_EQUAL_UINT8(2, p.len);
    TEST_ASSERT_EQUAL_HEX8(0x10, p.payload[0]);
    TEST_ASSERT_EQUAL_HEX8(0x20, p.payload[1]);
    TEST_ASSERT_FALSE(jacdacNextPacket(frame.data(), 0, frame.size(), pos, p));
    TEST_ASSERT_FALSE(jacdacNextPacket(frame.data(), 0, frame.size(), pos, p));  // and stays there
}

// One byte too many is too many; the last packet may do without its padding.
// Twins: test_packet_one_byte_longer_than_its_frame_is_dropped_mock and
// test_last_packet_without_padding_is_delivered_mock.
static void test_next_packet_reads_a_packet_that_ends_with_its_frame() {
    std::vector<uint8_t> frame = frameOf({0x03, 0x01, 0x01, 0x11, 0xC1, 0xC2, 0xC3});
    size_t pos = 12;
    JacdacPacket p;
    TEST_ASSERT_TRUE(jacdacNextPacket(frame.data(), 0, frame.size(), pos, p));
    TEST_ASSERT_EQUAL_UINT8(3, p.len);
    TEST_ASSERT_EQUAL_HEX8(0xC3, p.payload[2]);
    TEST_ASSERT_FALSE(jacdacNextPacket(frame.data(), 0, frame.size(), pos, p));
    frame = frameOf({0x04, 0x01, 0x01, 0x11, 0xC1, 0xC2, 0xC3});
    pos = 12;
    TEST_ASSERT_FALSE(jacdacNextPacket(frame.data(), 0, frame.size(), pos, p));
}

// One to three bytes after a whole packet: no room for the header of another one, nothing more
// is read, in the frame or after it.
// Twin: test_packet_cut_in_its_header_is_dropped_mock.
static void test_next_packet_drops_a_packet_cut_in_its_header() {
    // A second packet, empty: `inside` of its 4 bytes are in the frame, the others follow it in
    // the buffer.
    const std::vector<uint8_t> second = {0x00, 0x01, 0x02, 0x11};
    for (size_t inside = 1; inside <= 3; inside++) {
        std::vector<uint8_t> body = {0x04, 0x01, 0x01, 0x11, 0xC1, 0xC2, 0xC3, 0xC4};
        body.insert(body.end(), second.begin(), second.begin() + inside);
        std::vector<uint8_t> buf = frameOf(body);
        const size_t end = buf.size();
        buf.insert(buf.end(), second.begin() + inside, second.end());
        buf.resize(end + 8, 0x00);
        TEST_ASSERT_EQUAL_INT(end, jacdacFrameEnd(buf.data(), 0, buf.size()));
        size_t pos = 12;
        JacdacPacket p;
        TEST_ASSERT_TRUE(jacdacNextPacket(buf.data(), 0, end, pos, p));
        TEST_ASSERT_EQUAL_UINT8(4, p.len);
        TEST_ASSERT_EQUAL_HEX8(0xC4, p.payload[3]);
        TEST_ASSERT_FALSE(jacdacNextPacket(buf.data(), 0, end, pos, p));
    }
}

// Two and three packets in a frame, the last one without its padding: all read, in order, each
// with its own bytes.
// Twin: test_every_packet_of_a_frame_is_delivered_mock (its iter_packets line).
static void test_next_packet_reads_every_packet_of_a_frame() {
    const std::vector<uint8_t> first = {0x02, 0x01, 0x01, 0x11, 0x10, 0x20, 0x00, 0x00};
    const std::vector<uint8_t> second = {0x05, 0x02, 0x02, 0x11, 0xB1, 0xB2, 0xB3, 0xB4, 0xB5};
    const std::vector<uint8_t> third = {0x03, 0x03, 0x03, 0x11, 0xC1, 0xC2, 0xC3};
    for (const int count : {2, 3}) {
        std::vector<uint8_t> body = first;
        body.insert(body.end(), second.begin(), second.end());
        if (count == 3) {
            body.resize(8 + 12, 0x00);  // the second one is padded when another follows it
            body.insert(body.end(), third.begin(), third.end());
        }
        std::vector<uint8_t> frame = frameOf(body);
        TEST_ASSERT_EQUAL_INT(frame.size(), jacdacFrameEnd(frame.data(), 0, frame.size()));
        size_t pos = 12;
        JacdacPacket p;
        TEST_ASSERT_TRUE(jacdacNextPacket(frame.data(), 0, frame.size(), pos, p));
        TEST_ASSERT_EQUAL_UINT8(1, p.serviceIndex);
        TEST_ASSERT_EQUAL_HEX16(0x1101, p.command);
        TEST_ASSERT_EQUAL_UINT8(2, p.len);
        TEST_ASSERT_EQUAL_MEMORY(first.data() + 4, p.payload, 2);
        TEST_ASSERT_TRUE(jacdacNextPacket(frame.data(), 0, frame.size(), pos, p));
        TEST_ASSERT_EQUAL_UINT8(2, p.serviceIndex);
        TEST_ASSERT_EQUAL_HEX16(0x1102, p.command);
        TEST_ASSERT_EQUAL_UINT8(5, p.len);
        TEST_ASSERT_EQUAL_MEMORY(second.data() + 4, p.payload, 5);
        if (count == 3) {
            TEST_ASSERT_TRUE(jacdacNextPacket(frame.data(), 0, frame.size(), pos, p));
            TEST_ASSERT_EQUAL_UINT8(3, p.serviceIndex);
            TEST_ASSERT_EQUAL_HEX16(0x1103, p.command);
            TEST_ASSERT_EQUAL_UINT8(3, p.len);
            TEST_ASSERT_EQUAL_MEMORY(third.data() + 4, p.payload, 3);
        }
        TEST_ASSERT_FALSE(jacdacNextPacket(frame.data(), 0, frame.size(), pos, p));
    }
}

static void test_pack_frame_round_trip() {
    std::vector<uint8_t> ring = jacdacHex("943aa9036cc36b98");
    uint8_t payload[24] = {};
    uint8_t frame[64];
    size_t n = jacdacPackFrame(frame, sizeof(frame), ring.data(), JACDAC_CMD_FLAG, 1, 0x2002,
                               payload, sizeof(payload));
    TEST_ASSERT_EQUAL_UINT(12 + 4 + 24, n);
    TEST_ASSERT_EQUAL_INT(n, jacdacFrameEnd(frame, 0, n));
    size_t pos = 12;
    JacdacPacket p;
    TEST_ASSERT_TRUE(jacdacNextPacket(frame, 0, n, pos, p));
    TEST_ASSERT_EQUAL_UINT8(JACDAC_CMD_FLAG, p.flags);
    TEST_ASSERT_EQUAL_MEMORY(ring.data(), p.deviceId, 8);
    TEST_ASSERT_EQUAL_UINT8(1, p.serviceIndex);
    TEST_ASSERT_EQUAL_HEX16(0x2002, p.command);
    TEST_ASSERT_EQUAL_UINT8(24, p.len);
    TEST_ASSERT_EQUAL_MEMORY(payload, p.payload, 24);
}

static void test_pack_frame_pads_the_payload_to_4_bytes() {
    uint8_t id[8] = {};
    uint8_t one = 0x20;
    uint8_t frame[32];
    size_t n = jacdacPackFrame(frame, sizeof(frame), id, JACDAC_CMD_FLAG, 1, 0x2001, &one, 1);
    TEST_ASSERT_EQUAL_UINT(12 + 4 + 4, n);
    TEST_ASSERT_EQUAL_UINT8(8, frame[2]);
    size_t pos = 12;
    JacdacPacket p;
    TEST_ASSERT_TRUE(jacdacNextPacket(frame, 0, n, pos, p));
    TEST_ASSERT_EQUAL_UINT8(1, p.len);
    TEST_ASSERT_EQUAL_UINT8(0x20, p.payload[0]);
}

static void test_pack_frame_refuses_a_small_buffer() {
    uint8_t id[8] = {};
    uint8_t payload[24] = {};
    uint8_t frame[39];  // one byte short of 12 + 4 + 24
    TEST_ASSERT_EQUAL_UINT(0, jacdacPackFrame(frame, sizeof(frame), id, JACDAC_CMD_FLAG, 1, 0x2002,
                                              payload, sizeof(payload)));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_crc_of_bench_announces);
    RUN_TEST(test_crc_of_the_reference_text);
    RUN_TEST(test_crc_of_every_byte_value);
    RUN_TEST(test_frame_end_finds_frames_in_noise);
    RUN_TEST(test_frame_end_rejects_a_flipped_byte);
    RUN_TEST(test_frame_end_rejects_a_frame_longer_than_the_norm);
    RUN_TEST(test_next_packet_decodes_announce);
    RUN_TEST(test_next_packet_drops_a_packet_longer_than_its_frame);
    RUN_TEST(test_next_packet_stops_at_a_packet_longer_than_its_frame);
    RUN_TEST(test_next_packet_reads_a_packet_that_ends_with_its_frame);
    RUN_TEST(test_next_packet_drops_a_packet_cut_in_its_header);
    RUN_TEST(test_next_packet_reads_every_packet_of_a_frame);
    RUN_TEST(test_pack_frame_round_trip);
    RUN_TEST(test_pack_frame_pads_the_payload_to_4_bytes);
    RUN_TEST(test_pack_frame_refuses_a_small_buffer);
    return UNITY_END();
}
