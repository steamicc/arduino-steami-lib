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
    RUN_TEST(test_pack_frame_round_trip);
    RUN_TEST(test_pack_frame_pads_the_payload_to_4_bytes);
    RUN_TEST(test_pack_frame_refuses_a_small_buffer);
    return UNITY_END();
}
