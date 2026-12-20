// SPDX-License-Identifier: GPL-3.0-or-later
// What a module's receiver does with the shape of a frame on the Jacdac line.

#include <unity.h>

#include <vector>

#include "../../jacdac_emulator/LineDecoder.cpp"
#include "../../jacdac_emulator/LineRuns.cpp"
#include "../../jacdac_emulator/ModuleReceiver.cpp"
#include "JacdacFrame.h"
#include "JacdacLineSynth.h"

static const uint8_t ID[8] = {0xee, 0x01, 0, 0, 0, 0, 0, 0x01};

void setUp() {}
void tearDown() {}

using Bytes = std::vector<uint8_t>;

// A get frame (flag 0x01, service 1, command 0x1101, no payload): 16 bytes.
static Bytes getFrame16() {
    uint8_t buf[32];
    size_t n = jacdacPackFrame(buf, sizeof buf, ID, 0x01, 1, 0x1101, nullptr, 0);
    return Bytes(buf, buf + n);
}

// A write frame with a 4-byte payload: 20 bytes.
static Bytes writeFrame20() {
    const uint8_t payload[4] = {0x11, 0x22, 0x33, 0x44};
    uint8_t buf[32];
    size_t n = jacdacPackFrame(buf, sizeof buf, ID, 0x01, 1, 0x2001, payload, 4);
    return Bytes(buf, buf + n);
}

// A frame of `total` bytes (12 + size) with a valid CRC; the first packet declares serviceSize.
static Bytes sizedFrame(size_t total, uint8_t serviceSize) {
    Bytes f(total, 0x55);
    f[2] = static_cast<uint8_t>(total - 12);
    f[3] = 0x01;
    f[12] = serviceSize;
    uint16_t crc = jacdacCrc16(f.data(), 2, total);
    f[0] = crc & 0xff;
    f[1] = crc >> 8;
    return f;
}

static FrameShape shapeOf(const Bytes& bytes, const LineTiming& t) {
    LineDecoder dec;
    std::vector<FrameShape> out;
    auto runs = synthFrame(bytes, t);
    dec.feed(runs.data(), runs.size(), out);
    TEST_ASSERT_EQUAL(1, out.size());
    return out[0];
}

static void assertVerdict(Drop drop, bool panic, const Verdict& v) {
    TEST_ASSERT_EQUAL(static_cast<int>(drop), static_cast<int>(v.drop));
    TEST_ASSERT_EQUAL(panic, v.wouldPanic);
}

void test_spec_frame_accepted() {
    assertVerdict(Drop::None, false, judgeFrame(shapeOf(getFrame16(), LineTiming{}), {}));
}

// The three columns of the #784 table: KittenBot, STeaMi before #785, STeaMi after #785.
void test_784_frames_accepted_by_default() {
    LineTiming kitten;
    kitten.startPulse = 11;
    kitten.startGap = 46;
    kitten.endGap = 0;
    kitten.endPulse = 12;
    LineTiming before;
    before.startPulse = 10;
    before.startGap = 85;
    before.endGap = 92;
    before.endPulse = 36;
    LineTiming after;
    after.startPulse = 10;
    after.startGap = 24;
    after.endGap = 92;
    after.endPulse = 25;
    for (const LineTiming& t : {kitten, before, after}) {
        assertVerdict(Drop::None, false, judgeFrame(shapeOf(getFrame16(), t), {}));
    }
}

// Times in us after the end of the start pulse. Gap 24: byte 0 (0x72) spans 24-34, byte 1 (0x6c)
// 34-44, byte 2 (0x04) 44-54. Te = 30 is inside byte 0, whose first fall after 30 is bit 7 at 32.
// The USART starts there and reads 0xb1 (stop bit at 41.5 is high: a good byte). The next fall is
// byte 1's bit 7 at 42: it reads 0x11, and its stop bit at 51.5 is byte 2's bit 7 (low), a
// framing error. Two bytes with byte 2 of the frame (the size) at 0: Short. Byte 3 falls at 54,
// outside the 1 us window: no panic.
void test_short_gap_dropped_when_not_ready() {
    LineTiming after;
    after.startPulse = 10;
    after.startGap = 24;
    after.endGap = 92;
    after.endPulse = 25;
    ReceiverSettings s;
    s.rxReadyUs = 30;
    assertVerdict(Drop::Short, false, judgeFrame(shapeOf(getFrame16(), after), s));
}

void test_no_end_pulse_times_out() {
    LineTiming t;
    t.endPulse = -1;
    assertVerdict(Drop::Timeout, false, judgeFrame(shapeOf(getFrame16(), t), {}));
}

void test_late_data_times_out() {
    LineTiming t;
    t.startGap = 300;  // no byte by Te + 250 us
    assertVerdict(Drop::Timeout, false, judgeFrame(shapeOf(getFrame16(), t), {}));
}

void test_long_start_pulse_times_out() {
    LineTiming t;
    t.startPulse = 1100;
    assertVerdict(Drop::Timeout, false, judgeFrame(shapeOf(getFrame16(), t), {}));
}

// rx_timeout() runs between target_disable_irq() and target_enable_irq() (jd_physical.c): the
// "receiving" flag is cleared before any EXTI can run, so an edge latched meanwhile starts a new
// reception instead of panicking. A timeout never panics, even with bytes still on the line.
void test_timeout_with_edge_in_window_does_not_panic() {
    // Te = 10 us, so the timer fires 260 us after the pulse, inside byte 0 (255-265 us): no byte
    // has landed yet. Byte 0 (0x72) falls again at 262 us, within the 20 us window.
    LineTiming t;
    t.startGap = 255;
    FrameShape shape = shapeOf(getFrame16(), t);
    ReceiverSettings s;
    s.panicWindowUs = 20;
    assertVerdict(Drop::Timeout, false, judgeFrame(shape, s));
}

void test_bad_crc_dropped() {
    Bytes f = writeFrame20();
    f[14] ^= 0x04;  // one payload bit
    assertVerdict(Drop::Crc, false, judgeFrame(shapeOf(f, LineTiming{}), {}));
}

void test_truncated_frame_is_short() {
    Bytes f = getFrame16();
    f.resize(14);  // the end pulse comes before the declared 16 bytes
    assertVerdict(Drop::Short, false, judgeFrame(shapeOf(f, LineTiming{}), {}));
}

void test_zero_size_is_short() {
    Bytes f(16, 0);
    assertVerdict(Drop::Short, false, judgeFrame(shapeOf(f, LineTiming{}), {}));
}

void test_service_size_over_236_is_size() {
    assertVerdict(Drop::Size, false, judgeFrame(shapeOf(sizedFrame(40, 237), LineTiming{}), {}));
    assertVerdict(Drop::None, false, judgeFrame(shapeOf(sizedFrame(40, 236), LineTiming{}), {}));
}

void test_251_byte_frame_accepted() {
    assertVerdict(Drop::None, false, judgeFrame(shapeOf(sizedFrame(251, 100), LineTiming{}), {}));
}

// The DMA buffer holds 252 bytes: the transfer-complete interrupt ends the reception, and the
// end pulse falls 0.5 us later, inside the panic window.
void test_252_byte_frame_is_uart_drop() {
    assertVerdict(Drop::Uart, true, judgeFrame(shapeOf(sizedFrame(252, 100), LineTiming{}), {}));
}

// Byte 3 (0x01) starts 90 us after the pulse. With rxReadyUs = 91 the USART is enabled inside it
// and locks on the fall at 92 us (bit 1): it reads 0x40, whose stop bit lands on byte 4's start
// bit, a framing error at 101.5 us, in the middle of the data. Byte 4 falls again at 105 us.
void test_mid_frame_error_with_edge_panics() {
    FrameShape shape = shapeOf(getFrame16(), LineTiming{});
    ReceiverSettings s;
    s.rxReadyUs = 91;
    s.panicWindowUs = 20;
    assertVerdict(Drop::Short, true, judgeFrame(shape, s));
    s.panicWindowUs = 0;
    assertVerdict(Drop::Short, false, judgeFrame(shape, s));
}

void test_end_pulse_error_never_panics() {
    ReceiverSettings s;
    s.panicWindowUs = 20;  // a frame follows within 20 us, but the error is the end pulse
    assertVerdict(Drop::None, false, judgeFrame(shapeOf(getFrame16(), LineTiming{}), s));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_spec_frame_accepted);
    RUN_TEST(test_784_frames_accepted_by_default);
    RUN_TEST(test_short_gap_dropped_when_not_ready);
    RUN_TEST(test_no_end_pulse_times_out);
    RUN_TEST(test_late_data_times_out);
    RUN_TEST(test_long_start_pulse_times_out);
    RUN_TEST(test_timeout_with_edge_in_window_does_not_panic);
    RUN_TEST(test_bad_crc_dropped);
    RUN_TEST(test_truncated_frame_is_short);
    RUN_TEST(test_zero_size_is_short);
    RUN_TEST(test_service_size_over_236_is_size);
    RUN_TEST(test_251_byte_frame_accepted);
    RUN_TEST(test_252_byte_frame_is_uart_drop);
    RUN_TEST(test_mid_frame_error_with_edge_panics);
    RUN_TEST(test_end_pulse_error_never_panics);
    return UNITY_END();
}
