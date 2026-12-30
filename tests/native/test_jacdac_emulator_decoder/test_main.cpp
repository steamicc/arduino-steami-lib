// SPDX-License-Identifier: GPL-3.0-or-later
// Shape of the frames measured from the runs of the Jacdac line.

#include <unity.h>

#include <string>
#include <vector>

#include "../../jacdac_emulator/LineDecoder.cpp"
#include "../../jacdac_emulator/LineRuns.cpp"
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

static std::vector<FrameShape> decodeAll(const std::vector<Run>& runs) {
    LineDecoder dec;
    std::vector<FrameShape> out;
    dec.feed(runs.data(), runs.size(), out);
    return out;
}

// Ticks of a duration in microseconds, as the synth rounds it.
static uint32_t ticks(double us) {
    return static_cast<uint32_t>(lround(us * SAMPLES_PER_US));
}

static void assertBytes(const Bytes& want, const FrameShape& got) {
    TEST_ASSERT_EQUAL(want.size(), got.bytes.size());
    if (!want.empty()) {
        TEST_ASSERT_EQUAL_UINT8_ARRAY(want.data(), got.bytes.data(), want.size());
    }
}

void test_spec_frame_measured() {  // 11 / 60 / 0 / 0 / 12 us -> 44 / 240 / 0 / 0 / 48 ticks
    auto runs = synthFrame(getFrame16(), LineTiming{});
    auto s = decodeAll(runs);
    TEST_ASSERT_EQUAL(1, s.size());
    TEST_ASSERT_EQUAL(44, s[0].startPulse);
    TEST_ASSERT_EQUAL(240, s[0].startGap);
    TEST_ASSERT_EQUAL(0, s[0].maxByteGap);
    TEST_ASSERT_TRUE(s[0].hasEnd);
    TEST_ASSERT_EQUAL(0, s[0].endGap);
    TEST_ASSERT_EQUAL(48, s[0].endPulse);
    TEST_ASSERT_FALSE(s[0].hasFrameGap);
    TEST_ASSERT_EQUAL(16, s[0].bytes.size());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(getFrame16().data(), s[0].bytes.data(), 16);
}

static void checkColumn(double startPulse, double startGap, double endGap, double endPulse) {
    LineTiming t;
    t.startPulse = startPulse;
    t.startGap = startGap;
    t.endGap = endGap;
    t.endPulse = endPulse;
    auto s = decodeAll(synthFrame(getFrame16(), t));
    TEST_ASSERT_EQUAL(1, s.size());
    TEST_ASSERT_UINT32_WITHIN(1, ticks(startPulse), s[0].startPulse);
    TEST_ASSERT_UINT32_WITHIN(1, ticks(startGap), s[0].startGap);
    TEST_ASSERT_UINT32_WITHIN(1, 0, s[0].maxByteGap);
    TEST_ASSERT_TRUE(s[0].hasEnd);
    TEST_ASSERT_UINT32_WITHIN(1, ticks(endGap), s[0].endGap);
    TEST_ASSERT_UINT32_WITHIN(1, ticks(endPulse), s[0].endPulse);
    assertBytes(getFrame16(), s[0]);
}

void test_784_columns() {         // the three columns of the spec's #784 table
    checkColumn(11, 46, 0, 12);   // module
    checkColumn(10, 85, 92, 36);  // MicroPython before #785
    checkColumn(10, 24, 92, 25);  // MicroPython after #785
}

void test_zero_payload_not_a_pulse() {  // a set frame whose payload is 8 x 0x00
    uint8_t payload[8] = {0};
    uint8_t buf[64];
    size_t n = jacdacPackFrame(buf, sizeof buf, ID, 0x01, 1, 0x2101, payload, sizeof payload);
    Bytes frame(buf, buf + n);
    TEST_ASSERT_EQUAL(24, frame.size());
    auto s = decodeAll(synthFrame(frame, LineTiming{}));
    TEST_ASSERT_EQUAL(1, s.size());
    TEST_ASSERT_TRUE(s[0].hasEnd);
    TEST_ASSERT_EQUAL(48, s[0].endPulse);
    assertBytes(frame, s[0]);
}

void test_no_end_pulse() {  // endPulse = -1 -> hasEnd false, bytes complete
    LineTiming t;
    t.endPulse = -1;
    auto s = decodeAll(synthFrame(getFrame16(), t));
    TEST_ASSERT_EQUAL(1, s.size());
    TEST_ASSERT_FALSE(s[0].hasEnd);
    TEST_ASSERT_EQUAL(0, s[0].endGap);
    TEST_ASSERT_EQUAL(0, s[0].endPulse);
    TEST_ASSERT_EQUAL(44, s[0].startPulse);
    TEST_ASSERT_EQUAL(240, s[0].startGap);
    assertBytes(getFrame16(), s[0]);
    // The runs end with the last stop bit: 16 bytes of 10 bits at 4 ticks, after the start gap.
    uint64_t total = 0;
    for (const Run& r : s[0].runs) {
        total += r.ticks;
    }
    TEST_ASSERT_EQUAL(44 + 240 + 16 * 40, total);
}

void test_runs_of_a_frame() {  // from the start pulse to the end of the end pulse
    auto s = decodeAll(synthFrame(getFrame16(), LineTiming{}));
    TEST_ASSERT_EQUAL(1, s.size());
    TEST_ASSERT_EQUAL(0, s[0].runs.front().level);
    TEST_ASSERT_EQUAL(44, s[0].runs.front().ticks);
    TEST_ASSERT_EQUAL(0, s[0].runs.back().level);
    TEST_ASSERT_EQUAL(48, s[0].runs.back().ticks);
}

// Frame a, then frame b whose idle before is gapUs: the trailing idle of a is dropped.
static std::vector<Run> twoFrames(const Bytes& a, const LineTiming& ta, const Bytes& b,
                                  const LineTiming& tb) {
    std::vector<Run> runs = synthFrame(a, ta);
    runs.pop_back();
    std::vector<Run> second = synthFrame(b, tb);
    runs.insert(runs.end(), second.begin(), second.end());
    return runs;
}

void test_frame_gap_between_two_frames() {  // two frames 250 us apart -> frameGap 1000 ticks
    LineTiming second;
    second.idleBefore = 250;
    auto s = decodeAll(twoFrames(getFrame16(), LineTiming{}, getFrame16(), second));
    TEST_ASSERT_EQUAL(2, s.size());
    TEST_ASSERT_FALSE(s[0].hasFrameGap);
    TEST_ASSERT_TRUE(s[1].hasFrameGap);
    TEST_ASSERT_EQUAL(1000, s[1].frameGap);
    assertBytes(getFrame16(), s[0]);
    assertBytes(getFrame16(), s[1]);
}

void test_long_frame() {  // 252 bytes, byteGap 3 us -> maxByteGap 12, all bytes
    Bytes frame;
    for (int i = 0; i < 252; ++i) {
        frame.push_back(static_cast<uint8_t>(i * 7 + 3));
    }
    LineTiming t;
    t.byteGap = 3;
    auto s = decodeAll(synthFrame(frame, t));
    TEST_ASSERT_EQUAL(1, s.size());
    TEST_ASSERT_EQUAL(12, s[0].maxByteGap);
    TEST_ASSERT_TRUE(s[0].hasEnd);
    TEST_ASSERT_EQUAL(48, s[0].endPulse);
    assertBytes(frame, s[0]);
}

void test_shape_storage_is_capped() {  // 300 bytes: the shape keeps 256 bytes, still delivered
    Bytes frame;
    for (int i = 0; i < 300; ++i) {
        frame.push_back(static_cast<uint8_t>(i * 7 + 3));
    }
    auto s = decodeAll(synthFrame(frame, LineTiming{}));
    TEST_ASSERT_EQUAL(1, s.size());
    TEST_ASSERT_TRUE(s[0].hasEnd);
    TEST_ASSERT_EQUAL(44, s[0].startPulse);
    TEST_ASSERT_EQUAL(240, s[0].startGap);
    TEST_ASSERT_EQUAL(48, s[0].endPulse);
    TEST_ASSERT_EQUAL(SHAPE_BYTES_MAX, s[0].bytes.size());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(frame.data(), s[0].bytes.data(), SHAPE_BYTES_MAX);
    TEST_ASSERT_TRUE(s[0].runs.size() <= SHAPE_RUNS_MAX);
}

// The runs of a frame as the extractor emits them live: the end pulse's low run is the last one
// (the run after it is still open).
static std::vector<Run> withoutTrailingIdle(std::vector<Run> runs) {
    while (!runs.empty() && runs.back().level == 1) {
        runs.pop_back();
    }
    return runs;
}

void test_end_pulse_closes_the_frame_at_its_rising_edge() {
    auto runs = withoutTrailingIdle(synthFrame(getFrame16(), LineTiming{}));
    TEST_ASSERT_EQUAL(0, runs.back().level);
    auto s = decodeAll(runs);
    TEST_ASSERT_EQUAL(1, s.size());
    TEST_ASSERT_TRUE(s[0].hasEnd);
    TEST_ASSERT_EQUAL(48, s[0].endPulse);
    assertBytes(getFrame16(), s[0]);
}

void test_open_idle_run_closes_a_frame_without_end_pulse() {
    LineTiming t;
    t.endPulse = -1;
    auto runs = withoutTrailingIdle(synthFrame(getFrame16(), t));
    LineDecoder dec;
    std::vector<FrameShape> out;
    dec.feed(runs.data(), runs.size(), out);  // the last bits of the last byte are in the open run
    Run open{1, 100};
    dec.feed(nullptr, 0, out, &open);
    TEST_ASSERT_EQUAL(0, out.size());  // 25 us of idle: not yet
    open.ticks = END_SEARCH_TICKS + 4;
    dec.feed(nullptr, 0, out, &open);
    TEST_ASSERT_EQUAL(1, out.size());
    TEST_ASSERT_FALSE(out[0].hasEnd);
    assertBytes(getFrame16(), out[0]);
}

void test_open_run_gives_the_last_byte_its_stop_bit() {  // a last byte ending low then high
    Bytes frame = {0x00};  // data bits all low, stop bit high: the stop bit is in the open run
    LineTiming t;
    t.endPulse = -1;
    auto runs = synthFrame(frame, t);
    while (runs.back().level == 1) {
        runs.pop_back();  // the stop bit and the idle after it
    }
    LineDecoder dec;
    std::vector<FrameShape> out;
    dec.feed(runs.data(), runs.size(), out);
    Run open{1, 30};
    dec.feed(nullptr, 0, out, &open);
    open.ticks = END_SEARCH_TICKS + 40;
    dec.feed(nullptr, 0, out, &open);
    TEST_ASSERT_EQUAL(1, out.size());
    assertBytes(frame, out[0]);
}

void test_resync_after_noise() {  // 2 us low glitches, then a frame: the frame is measured
    std::vector<Run> runs = {{1, 400}, {0, 8}, {1, 200}, {0, 8}, {1, 30}, {0, 8}};
    std::vector<Run> frame = synthFrame(getFrame16(), LineTiming{});
    runs.insert(runs.end(), frame.begin(), frame.end());
    auto s = decodeAll(runs);
    TEST_ASSERT_EQUAL(1, s.size());
    TEST_ASSERT_EQUAL(44, s[0].startPulse);
    TEST_ASSERT_EQUAL(240, s[0].startGap);
    TEST_ASSERT_EQUAL(48, s[0].endPulse);
    assertBytes(getFrame16(), s[0]);
}

void test_pulse_without_idle_is_not_a_start() {  // a low run after only 10 us of high
    std::vector<Run> runs = {{1, 400}, {0, 8}, {1, 40}, {0, 44}, {1, 240}};
    std::vector<Run> frame = synthFrame(getFrame16(), LineTiming{});
    runs.insert(runs.end(), frame.begin(), frame.end());
    auto s = decodeAll(runs);
    TEST_ASSERT_EQUAL(1, s.size());
    assertBytes(getFrame16(), s[0]);
}

void test_late_data_start() {  // data 300 us after the start pulse: decoded, startGap kept
    LineTiming t;
    t.startGap = 300;
    auto s = decodeAll(synthFrame(getFrame16(), t));
    TEST_ASSERT_EQUAL(1, s.size());
    TEST_ASSERT_UINT32_WITHIN(1, 1200, s[0].startGap);
    TEST_ASSERT_TRUE(s[0].hasEnd);
    TEST_ASSERT_EQUAL(48, s[0].endPulse);
    assertBytes(getFrame16(), s[0]);
}

static std::vector<Run> loneStartPulse() {  // pulse, then 1.5 ms of high: no data edge
    LineTiming t;
    t.startGap = 1500;
    t.endPulse = -1;
    return synthFrame(Bytes(), t);
}

void test_no_data_edge_emits_lone_pulse() {
    auto s = decodeAll(loneStartPulse());
    TEST_ASSERT_EQUAL(1, s.size());
    TEST_ASSERT_EQUAL(44, s[0].startPulse);
    TEST_ASSERT_EQUAL(FIRST_EDGE_MAX_TICKS, s[0].startGap);
    TEST_ASSERT_EQUAL(0, s[0].bytes.size());
    TEST_ASSERT_FALSE(s[0].hasEnd);
    TEST_ASSERT_EQUAL(2, s[0].runs.size());
    TEST_ASSERT_EQUAL(0, s[0].runs[0].level);
    TEST_ASSERT_EQUAL(44, s[0].runs[0].ticks);
    TEST_ASSERT_EQUAL(1, s[0].runs[1].level);
    TEST_ASSERT_EQUAL(FIRST_EDGE_MAX_TICKS, s[0].runs[1].ticks);
}

// A second pulse where the first start bit is expected, after 100 us of high: a new start pulse.
static std::vector<Run> pulseThenFrame() {
    std::vector<Run> runs = {{1, 1200}, {0, 44}, {1, 400}};
    LineTiming t;
    t.idleBefore = 0;
    std::vector<Run> frame = synthFrame(getFrame16(), t);
    runs.insert(runs.end(), frame.begin(), frame.end());
    return runs;
}

void test_second_pulse_after_idle_restarts() {
    auto s = decodeAll(pulseThenFrame());
    TEST_ASSERT_EQUAL(2, s.size());
    TEST_ASSERT_EQUAL(44, s[0].startPulse);
    TEST_ASSERT_EQUAL(400, s[0].startGap);
    TEST_ASSERT_EQUAL(0, s[0].bytes.size());
    TEST_ASSERT_FALSE(s[0].hasEnd);
    TEST_ASSERT_EQUAL(2, s[0].runs.size());
    TEST_ASSERT_TRUE(s[1].hasFrameGap);
    TEST_ASSERT_EQUAL(400, s[1].frameGap);
    TEST_ASSERT_TRUE(s[1].hasEnd);
    assertBytes(getFrame16(), s[1]);
}

void test_second_pulse_too_close_is_noise() {  // only 10 us of high before it: abandoned
    std::vector<Run> runs = {{1, 1200}, {0, 44}, {1, 40}, {0, 44}};
    std::vector<Run> frame = synthFrame(getFrame16(), LineTiming{});
    runs.insert(runs.end(), frame.begin(), frame.end());
    auto s = decodeAll(runs);
    TEST_ASSERT_EQUAL(1, s.size());
    TEST_ASSERT_FALSE(s[0].hasFrameGap);
    assertBytes(getFrame16(), s[0]);
}

static void assertSame(const FrameShape& want, const FrameShape& got) {
    TEST_ASSERT_EQUAL(want.startPulse, got.startPulse);
    TEST_ASSERT_EQUAL(want.startGap, got.startGap);
    TEST_ASSERT_EQUAL(want.maxByteGap, got.maxByteGap);
    TEST_ASSERT_EQUAL(want.hasEnd, got.hasEnd);
    TEST_ASSERT_EQUAL(want.endGap, got.endGap);
    TEST_ASSERT_EQUAL(want.endPulse, got.endPulse);
    TEST_ASSERT_EQUAL(want.hasFrameGap, got.hasFrameGap);
    TEST_ASSERT_EQUAL(want.frameGap, got.frameGap);
    assertBytes(want.bytes, got);
    TEST_ASSERT_EQUAL(want.runs.size(), got.runs.size());
    for (size_t i = 0; i < want.runs.size(); ++i) {
        TEST_ASSERT_EQUAL(want.runs[i].level, got.runs[i].level);
        TEST_ASSERT_EQUAL(want.runs[i].ticks, got.runs[i].ticks);
    }
}

static void assertSameAll(const std::vector<FrameShape>& want, const std::vector<FrameShape>& got) {
    TEST_ASSERT_EQUAL(want.size(), got.size());
    for (size_t i = 0; i < want.size(); ++i) {
        assertSame(want[i], got[i]);
    }
}

static std::vector<FrameShape> decodeSplit(const std::vector<Run>& a, const std::vector<Run>& b) {
    LineDecoder dec;
    std::vector<FrameShape> out;
    dec.feed(a.data(), a.size(), out);
    dec.feed(b.data(), b.size(), out);
    return out;
}

static void checkEverySplit(const std::vector<Run>& runs) {
    const std::vector<FrameShape> whole = decodeAll(runs);
    TEST_ASSERT_TRUE(whole.size() >= 1);
    for (size_t k = 0; k <= runs.size(); ++k) {  // between two runs
        std::vector<Run> a(runs.begin(), runs.begin() + k), b(runs.begin() + k, runs.end());
        assertSameAll(whole, decodeSplit(a, b));
    }
    // No split inside a run: every run fed is finished (the extractor emits a run at its level
    // change), so a run is never fed in two pieces.
    // One run at a time.
    LineDecoder dec;
    std::vector<FrameShape> out;
    for (const Run& r : runs) {
        dec.feed(&r, 1, out);
    }
    assertSameAll(whole, out);
}

void test_split_feeds_same_shape() {  // every split point of the run list: same FrameShape
    LineTiming mp;                    // MicroPython before #785, with byte gaps
    mp.startPulse = 10;
    mp.startGap = 85;
    mp.byteGap = 2;
    mp.endGap = 92;
    mp.endPulse = 36;
    LineTiming gapped;
    gapped.idleBefore = 250;
    checkEverySplit(twoFrames(getFrame16(), mp, getFrame16(), gapped));
    LineTiming noEnd;
    noEnd.endPulse = -1;
    checkEverySplit(twoFrames(getFrame16(), noEnd, getFrame16(), gapped));
    checkEverySplit(synthFrame(getFrame16(), LineTiming{}));
    checkEverySplit(loneStartPulse());
    checkEverySplit(pulseThenFrame());
}

// Two frames caught on the bench (https://github.com/steamicc/arduino-steami-lib/issues/579), with
// 300 us of high line around them: positive when the line is high, negative when it is low. Their
// first byte lasts 39 ticks, not 40: the next start bit falls one tick before the expected end of
// the byte.
static const std::vector<int> CAUGHT_IN_A_ROW = {
    1200, -49, 257, -19, 8,  -8,  4,  -8,  4,   -4, 12,  -8,  4,   -12, 4,   -20, 4,   -4, 4,
    -28,  4,   -8,  12,  -4, 16,  -8, 4,   -24, 4,  -36, 4,   -36, 4,   -36, 4,   -36, 4,  -36,
    4,    -4,  4,   -28, 4,  -36, 4,  -36, 4,   -4, 4,   -24, 8,   -36, 4,   -48, 1200};
static const std::vector<int> CAUGHT_UNDER_INTERRUPTS = {
    1200, -48, 257, -15, 4, -12, 8, -12, 4, -4,  4, -12, 4, -12, 4, -20, 4,   -4, 4, -28, 4, -8,
    12,   -4,  16,  -8,  4, -24, 4, -36, 4, -36, 4, -36, 4, -36, 4, -36, 4,   -4, 4, -28, 4, -36,
    4,    -4,  4,   -28, 4, -4,  4, -28, 4, -4,  4, -12, 4, -12, 4, -48, 1200};

// Decodes the runs drained twice: once after `cut` ticks, wherever that falls in a run, then at the
// end.
static std::vector<FrameShape> decodeCutAt(const std::vector<int>& caught, uint32_t cut) {
    LineDecoder dec;
    std::vector<FrameShape> out;
    std::vector<Run> before, after;
    Run open{0, 0};
    uint32_t clock = 0;
    for (int signedTicks : caught) {
        const Run run{static_cast<uint8_t>(signedTicks > 0 ? 1 : 0),
                      static_cast<uint32_t>(signedTicks > 0 ? signedTicks : -signedTicks)};
        if (clock + run.ticks <= cut) {
            before.push_back(run);
        } else {
            if (clock < cut) {
                open = Run{run.level, cut - clock};
            }
            after.push_back(run);
        }
        clock += run.ticks;
    }
    dec.feed(before.data(), before.size(), out, open.ticks > 0 ? &open : nullptr);
    dec.feed(after.data(), after.size(), out);
    return out;
}

static void checkEveryCut(const std::vector<int>& caught, const Bytes& want) {
    uint32_t total = 0;
    for (int signedTicks : caught) {
        total += static_cast<uint32_t>(signedTicks > 0 ? signedTicks : -signedTicks);
    }
    std::string wrong;
    for (uint32_t cut = 1; cut < total; ++cut) {
        const std::vector<FrameShape> out = decodeCutAt(caught, cut);
        if (out.size() != 1 || out[0].bytes != want || !out[0].hasEnd) {
            wrong += " " + std::to_string(cut) + ":" +
                     (out.empty() ? "none" : std::to_string(out[0].bytes.size()));
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(wrong.empty(), ("cut:bytes" + wrong).c_str());
}

void test_a_start_bit_seen_one_tick_early_is_not_skipped() {
    checkEveryCut(CAUGHT_IN_A_ROW,
                  {0x30, 0x3a, 0x04, 0x01, 0xee, 0x02, 0, 0, 0, 0, 0, 0x01, 0, 0, 0x81, 0});
}

void test_the_same_under_interrupts() {
    checkEveryCut(CAUGHT_UNDER_INTERRUPTS,
                  {0x88, 0x14, 0x04, 0x01, 0xee, 0x02, 0, 0, 0, 0, 0, 0x01, 0, 0x01, 0x01, 0x11});
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_spec_frame_measured);
    RUN_TEST(test_784_columns);
    RUN_TEST(test_zero_payload_not_a_pulse);
    RUN_TEST(test_no_end_pulse);
    RUN_TEST(test_runs_of_a_frame);
    RUN_TEST(test_frame_gap_between_two_frames);
    RUN_TEST(test_long_frame);
    RUN_TEST(test_shape_storage_is_capped);
    RUN_TEST(test_end_pulse_closes_the_frame_at_its_rising_edge);
    RUN_TEST(test_open_idle_run_closes_a_frame_without_end_pulse);
    RUN_TEST(test_open_run_gives_the_last_byte_its_stop_bit);
    RUN_TEST(test_resync_after_noise);
    RUN_TEST(test_pulse_without_idle_is_not_a_start);
    RUN_TEST(test_late_data_start);
    RUN_TEST(test_no_data_edge_emits_lone_pulse);
    RUN_TEST(test_second_pulse_after_idle_restarts);
    RUN_TEST(test_second_pulse_too_close_is_noise);
    RUN_TEST(test_split_feeds_same_shape);
    RUN_TEST(test_a_start_bit_seen_one_tick_early_is_not_skipped);
    RUN_TEST(test_the_same_under_interrupts);
    return UNITY_END();
}
