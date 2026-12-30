// SPDX-License-Identifier: GPL-3.0-or-later
// The gate between the frame scanner and the emulator: it accepts or drops each frame by the
// verdict of the receiver model, and counts the deviations (the `physical` command).

#include <unity.h>

#include <string>
#include <vector>

#include "../../jacdac_emulator/EmulatorCore.cpp"
#include "../../jacdac_emulator/FrameScanner.cpp"
#include "../../jacdac_emulator/Json.cpp"
#include "../../jacdac_emulator/LineDecoder.cpp"
#include "../../jacdac_emulator/LineRuns.cpp"
#include "../../jacdac_emulator/LineTrace.cpp"
#include "../../jacdac_emulator/ModuleModel.cpp"
#include "../../jacdac_emulator/ModuleReceiver.cpp"
#include "../../jacdac_emulator/PhysicalCheck.cpp"
#include "JacdacLineSynth.h"

static const uint8_t ID[8] = {0xee, 0x01, 0, 0, 0, 0, 0, 0x01};

void setUp() {}
void tearDown() {}

using Bytes = std::vector<uint8_t>;

class FakeLine : public LineControl {
   public:
    bool start() override {
        starts++;
        return true;
    }
    void stop() override { stops++; }
    uint64_t lostSamples() override { return lost; }
    int starts = 0, stops = 0;
    uint64_t lost = 0;
};

// A get frame (command flag 0x01 by default, service 1, command 0x1101): 16 bytes.
static Bytes getFrame(uint8_t flags = 0x01) {
    uint8_t buf[32];
    size_t n = jacdacPackFrame(buf, sizeof buf, ID, flags, 1, 0x1101, nullptr, 0);
    return Bytes(buf, buf + n);
}

// The decoder's shape of `bytes` sent with timing `t`.
static FrameShape shapeOf(const Bytes& bytes, const LineTiming& t = LineTiming{}) {
    LineDecoder dec;
    std::vector<FrameShape> out;
    auto runs = synthFrame(bytes, t);
    dec.feed(runs.data(), runs.size(), out);
    TEST_ASSERT_EQUAL(1, out.size());
    return out[0];
}

// The frame as the STeaMi sends it after #785: 10 us pulse, 24 us gap, 92 us end gap, 25 us pulse.
static LineTiming after785() {
    LineTiming t;
    t.startPulse = 10;
    t.startGap = 24;
    t.endGap = 92;
    t.endPulse = 25;
    return t;
}

static void shapes(PhysicalCheck& check, const FrameShape& s, uint32_t nowMs) {
    check.shapes(std::vector<FrameShape>{s}, nowMs);
}

static void frame(PhysicalCheck& check, const Bytes& f, uint32_t nowMs) {
    check.frame(f.data(), f.size(), nowMs);
}

// The number after `"key": ` in an answer (`"key"` closes at the quote, so `byte_gap` and
// `byte_gap_us` are told apart).
static double numberOf(const std::string& answer, const char* key) {
    size_t at = answer.find(std::string("\"") + key + "\": ");
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, answer.c_str());
    return std::stod(answer.substr(at + strlen(key) + 4));
}

static bool contains(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}

// A plugged keycap, a check attached to the emulator.
struct Rig {
    Rig() : check(emu, line) {
        emu.attachPhysical(&check);
        emu.execute("plug keycap", 0);
        emu.execute("stats", 0);
    }
    uint32_t gets() { return emu.slots.begin()->second.gets; }
    uint32_t stat(const char* key) {
        return static_cast<uint32_t>(numberOf(emu.execute("stats", 0), key));
    }
    std::string physical(uint32_t nowMs = 0) { return emu.execute("physical", nowMs); }

    Emulator emu;
    FakeLine line;
    PhysicalCheck check;
};

void test_off_delivers_at_once() {
    Rig rig;
    frame(rig.check, getFrame(), 0);
    TEST_ASSERT_EQUAL_UINT32(1, rig.gets());
    TEST_ASSERT_EQUAL_UINT32(1, rig.stat("frames"));
    std::string answer = rig.physical();
    TEST_ASSERT_TRUE(contains(answer, "\"on\": false"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "frames"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "dropped"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "unmeasured"));
    TEST_ASSERT_EQUAL(0, rig.line.starts);
}

void test_on_accepted_frame_answers() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    shapes(rig.check, shapeOf(getFrame()), 0);
    frame(rig.check, getFrame(), 1);
    TEST_ASSERT_EQUAL_UINT32(1, rig.gets());
    std::string answer = rig.physical();
    TEST_ASSERT_TRUE(contains(answer, "\"on\": true"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "frames"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "dropped"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "unmeasured"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "would_panic"));
}

void test_on_dropped_frame_not_answered() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    TEST_ASSERT_EQUAL_STRING("OK {}", rig.emu.execute("physical rx_ready 30", 0).c_str());
    shapes(rig.check, shapeOf(getFrame(), after785()), 0);
    frame(rig.check, getFrame(), 1);
    TEST_ASSERT_EQUAL_UINT32(0, rig.gets());
    TEST_ASSERT_EQUAL_UINT32(0, rig.stat("frames"));
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(1, numberOf(answer, "frames"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "dropped"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "short"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "crc"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "unmeasured"));
}

void test_frame_before_shape_is_held_then_delivered() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    frame(rig.check, getFrame(), 0);
    TEST_ASSERT_EQUAL_UINT32(0, rig.gets());  // held: no verdict yet
    shapes(rig.check, shapeOf(getFrame()), 2);
    TEST_ASSERT_EQUAL_UINT32(1, rig.gets());
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(1, numberOf(answer, "frames"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "unmeasured"));
}

void test_held_frame_times_out_unmeasured() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    frame(rig.check, getFrame(), 0);
    rig.check.poll(4);
    TEST_ASSERT_EQUAL_UINT32(0, rig.gets());  // 5 ms not over yet
    rig.check.poll(6);
    TEST_ASSERT_EQUAL_UINT32(1, rig.gets());
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(1, numberOf(answer, "unmeasured"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "frames"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "dropped"));
}

void test_own_frames_not_counted() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    Bytes own = getFrame(0x00);
    shapes(rig.check, shapeOf(own, after785()), 0);
    frame(rig.check, own, 1);  // delivered at once, without a verdict: never held
    rig.check.poll(10);
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(0, numberOf(answer, "frames"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "unmeasured"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "start_pulse"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "end_pulse"));
}

// The "after #785" column of the #784 table: pulse 10, gap 24, end gap 92, end pulse 25.
void test_out_of_spec_counts_784_after_column() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    shapes(rig.check, shapeOf(getFrame(), after785()), 0);
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(1, numberOf(answer, "start_pulse"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "start_gap"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "end_gap"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "end_pulse"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "byte_gap"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "frame_gap"));
    TEST_ASSERT_EQUAL(10.0, numberOf(answer, "start_pulse_us"));
    TEST_ASSERT_EQUAL(24.0, numberOf(answer, "start_gap_us"));
    TEST_ASSERT_EQUAL(92.0, numberOf(answer, "end_gap_us"));
    TEST_ASSERT_EQUAL(25.0, numberOf(answer, "end_pulse_us"));
    TEST_ASSERT_TRUE(contains(answer, "\"frame_gap_us\": null"));
}

void test_spec_frame_has_no_deviation_and_a_missing_end_counts_both() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    shapes(rig.check, shapeOf(getFrame()), 0);  // spec: 11, 60, 0, 0, 12
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(0, numberOf(answer, "start_pulse"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "start_gap"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "end_gap"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "end_pulse"));
    LineTiming noEnd;
    noEnd.endPulse = -1;
    shapes(rig.check, shapeOf(getFrame(), noEnd), 1);
    answer = rig.physical();
    TEST_ASSERT_EQUAL(1, numberOf(answer, "end_gap"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "end_pulse"));
    TEST_ASSERT_TRUE(contains(answer, "\"end_gap_us\": null"));
    TEST_ASSERT_TRUE(contains(answer, "\"end_pulse_us\": null"));
}

// The smallest gap between two command frames since the last `physical`: what a test of the
// 1 ms between two frames of the library asserts on. Read in microseconds, cleared by the read.
void test_smallest_gap_between_two_command_frames() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    TEST_ASSERT_TRUE(contains(rig.physical(), "\"frame_gap_min_us\": null"));
    FrameShape f = shapeOf(getFrame());
    f.hasFrameGap = true;
    f.frameGap = 300 * SAMPLES_PER_US;
    shapes(rig.check, f, 0);  // first frame: no command frame before it
    f.frameGap = 1500 * SAMPLES_PER_US;
    shapes(rig.check, f, 1);
    f.frameGap = 1020 * SAMPLES_PER_US;
    shapes(rig.check, f, 2);
    f.frameGap = 1200 * SAMPLES_PER_US;
    shapes(rig.check, f, 3);
    shapes(rig.check, shapeOf(getFrame(0x00)), 4);  // the emulator's own
    f.frameGap = 50 * SAMPLES_PER_US;
    shapes(rig.check, f, 5);  // after its own: not a gap between two command frames
    TEST_ASSERT_EQUAL(1020.0, numberOf(rig.physical(), "frame_gap_min_us"));
    TEST_ASSERT_TRUE(contains(rig.physical(), "\"frame_gap_min_us\": null"));
}

void test_frame_gap_only_between_two_command_frames() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    FrameShape close = shapeOf(getFrame());
    close.hasFrameGap = true;
    close.frameGap = 100 * SAMPLES_PER_US;  // under 200 us
    FrameShape own = shapeOf(getFrame(0x00));
    FrameShape afterOwn = close;
    shapes(rig.check, close, 0);  // first frame: no command frame before it
    TEST_ASSERT_EQUAL(0, numberOf(rig.physical(), "frame_gap"));
    shapes(rig.check, close, 1);  // after a command frame
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(1, numberOf(answer, "frame_gap"));
    TEST_ASSERT_EQUAL(100.0, numberOf(answer, "frame_gap_us"));
    shapes(rig.check, own, 2);
    shapes(rig.check, afterOwn, 3);  // the frame before it was the emulator's own
    TEST_ASSERT_EQUAL(0, numberOf(rig.physical(), "frame_gap"));
}

void test_byte_gap_counts_past_80_us() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    LineTiming t;
    t.byteGap = 90;
    shapes(rig.check, shapeOf(getFrame(), t), 0);
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(1, numberOf(answer, "byte_gap"));
    TEST_ASSERT_EQUAL(90.0, numberOf(answer, "byte_gap_us"));
}

// A 252-byte frame fills the DMA buffer: the transfer-complete interrupt ends the reception and
// the end pulse falls inside the panic window (the receiver test of the same case).
void test_would_panic_is_counted() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    Bytes f(252, 0x55);
    f[2] = 240;
    f[3] = 0x01;
    f[12] = 100;
    uint16_t crc = jacdacCrc16(f.data(), 2, f.size());
    f[0] = crc & 0xff;
    f[1] = crc >> 8;
    shapes(rig.check, shapeOf(f), 0);
    frame(rig.check, f, 1);
    TEST_ASSERT_EQUAL_UINT32(0, rig.gets());
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(1, numberOf(answer, "frames"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "would_panic"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "dropped"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "uart"));
}

void test_physical_reads_and_clears() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    rig.emu.execute("physical rx_ready 30", 0);
    shapes(rig.check, shapeOf(getFrame(), after785()), 0);
    frame(rig.check, getFrame(), 1);
    std::string first = rig.physical();
    TEST_ASSERT_EQUAL(1, numberOf(first, "dropped"));
    std::string second = rig.physical();
    TEST_ASSERT_EQUAL(0, numberOf(second, "frames"));
    TEST_ASSERT_EQUAL(0, numberOf(second, "dropped"));
    TEST_ASSERT_EQUAL(0, numberOf(second, "short"));
    TEST_ASSERT_EQUAL(0, numberOf(second, "start_pulse"));
    TEST_ASSERT_EQUAL(30, numberOf(second, "rx_ready_us"));       // settings kept
    TEST_ASSERT_EQUAL(10.0, numberOf(second, "start_pulse_us"));  // last kept
}

void test_lost_samples_are_counted_since_the_previous_read() {
    Rig rig;
    rig.line.lost = 5;
    rig.emu.execute("physical on", 0);  // starts counting from here
    rig.line.lost = 8;
    TEST_ASSERT_EQUAL(3, numberOf(rig.physical(), "lost_samples"));
    rig.line.lost = 9;
    TEST_ASSERT_EQUAL(1, numberOf(rig.physical(), "lost_samples"));
    TEST_ASSERT_EQUAL(0, numberOf(rig.physical(), "lost_samples"));
}

void test_hello_has_capability() {
    Rig rig;
    TEST_ASSERT_EQUAL_STRING("OK {\"protocol\": 6, \"impl\": \"arduino\", \"physical\": true}",
                             rig.emu.execute("hello", 0).c_str());
}

void test_core_without_a_check_answers_unknown_command() {
    Emulator emu;
    TEST_ASSERT_EQUAL_STRING("ERR unknown command physical", emu.execute("physical", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("OK {\"protocol\": 6, \"impl\": \"arduino\"}",
                             emu.execute("hello", 0).c_str());
}

void test_settings_range() {
    Rig rig;
    TEST_ASSERT_EQUAL_STRING("OK {}", rig.emu.execute("physical rx_ready 200", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR value out of range",
                             rig.emu.execute("physical rx_ready 201", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR value out of range",
                             rig.emu.execute("physical rx_ready -1", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("OK {}", rig.emu.execute("physical panic_window 20", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR value out of range",
                             rig.emu.execute("physical panic_window 21", 0).c_str());
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(200, numberOf(answer, "rx_ready_us"));
    TEST_ASSERT_EQUAL(20, numberOf(answer, "panic_window_us"));
}

void test_off_and_reset_release_held_frames() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    frame(rig.check, getFrame(), 0);
    TEST_ASSERT_EQUAL_UINT32(0, rig.gets());
    TEST_ASSERT_EQUAL_STRING("OK {}", rig.emu.execute("physical off", 1).c_str());
    TEST_ASSERT_EQUAL_UINT32(1, rig.gets());
    TEST_ASSERT_EQUAL(1, rig.line.stops);
    TEST_ASSERT_FALSE(rig.check.on());

    rig.emu.execute("physical on", 2);
    rig.emu.execute("physical rx_ready 77", 2);
    TEST_ASSERT_EQUAL_UINT32(1, rig.stat("frames"));  // the first one; stats clears itself
    frame(rig.check, getFrame(), 2);
    TEST_ASSERT_EQUAL_UINT32(0, rig.stat("frames"));  // held
    TEST_ASSERT_EQUAL_STRING("OK {}", rig.emu.execute("reset", 3).c_str());
    TEST_ASSERT_EQUAL_UINT32(1, rig.stat("frames"));  // released
    TEST_ASSERT_FALSE(rig.check.on());
    TEST_ASSERT_EQUAL(2, rig.line.stops);
    TEST_ASSERT_EQUAL(10, numberOf(rig.physical(), "rx_ready_us"));  // defaults back
}

void test_physical_while_off_answers_zero_counters() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    rig.emu.execute("physical rx_ready 30", 0);
    shapes(rig.check, shapeOf(getFrame(), after785()), 0);
    frame(rig.check, getFrame(), 1);
    rig.line.lost = 4;
    rig.emu.execute("physical off", 2);
    std::string answer = rig.physical();
    TEST_ASSERT_TRUE(contains(answer, "\"on\": false"));
    for (const char* key : {"frames", "unmeasured", "lost_samples", "dropped", "would_panic",
                            "timeout", "short", "crc", "size", "uart", "start_pulse", "start_gap",
                            "byte_gap", "end_gap", "end_pulse", "frame_gap"})
        TEST_ASSERT_EQUAL_MESSAGE(0, numberOf(answer, key), key);
    TEST_ASSERT_EQUAL(30, numberOf(answer, "rx_ready_us"));       // settings kept
    TEST_ASSERT_EQUAL(10.0, numberOf(answer, "start_pulse_us"));  // last kept
}

void test_on_twice_keeps_one_start() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    rig.emu.execute("physical on", 0);
    TEST_ASSERT_EQUAL(1, rig.line.starts);
    rig.emu.execute("physical off", 0);
    rig.emu.execute("physical off", 0);
    TEST_ASSERT_EQUAL(1, rig.line.stops);
    rig.emu.execute("physical on", 0);
    TEST_ASSERT_EQUAL(2, rig.line.starts);
}

void test_old_verdicts_are_forgotten() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    shapes(rig.check, shapeOf(getFrame()), 0);
    frame(rig.check, getFrame(), 11);  // the verdict is 11 ms old: not found, held
    TEST_ASSERT_EQUAL_UINT32(0, rig.gets());
    rig.check.poll(17);
    TEST_ASSERT_EQUAL_UINT32(1, rig.gets());
    TEST_ASSERT_EQUAL(1, numberOf(rig.physical(), "unmeasured"));
}

// A verdict no scanner frame takes (the emulator's USART lost the frame too) is counted when it
// expires, as if a frame had taken it.
void test_expired_drop_verdict_is_counted() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    rig.emu.execute("physical rx_ready 30", 0);
    shapes(rig.check, shapeOf(getFrame(), after785()), 0);
    rig.check.poll(5);  // not expired yet: nothing counted
    TEST_ASSERT_EQUAL(0, numberOf(rig.emu.execute("physical", 5), "dropped"));
    rig.check.poll(11);
    TEST_ASSERT_EQUAL_UINT32(0, rig.gets());
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(1, numberOf(answer, "frames"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "dropped"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "short"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "unmeasured"));
}

void test_expired_would_panic_verdict_is_counted() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    Bytes f(252, 0x55);
    f[2] = 240;
    f[3] = 0x01;
    f[12] = 100;
    uint16_t crc = jacdacCrc16(f.data(), 2, f.size());
    f[0] = crc & 0xff;
    f[1] = crc >> 8;
    shapes(rig.check, shapeOf(f), 0);
    rig.check.poll(11);
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(1, numberOf(answer, "would_panic"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "dropped"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "uart"));
}

void test_a_verdict_taken_by_a_frame_is_counted_once() {
    Rig rig;
    rig.emu.execute("physical on", 0);
    rig.emu.execute("physical rx_ready 30", 0);
    shapes(rig.check, shapeOf(getFrame(), after785()), 0);
    frame(rig.check, getFrame(), 1);
    rig.check.poll(50);  // far past the expiry
    rig.check.shapes(std::vector<FrameShape>(), 100);
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(1, numberOf(answer, "frames"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "dropped"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "short"));
}

void test_lost_samples_never_underflow() {  // the count goes 5, then 4: 0, not a huge number
    Rig rig;
    rig.line.lost = 5;
    rig.emu.execute("physical on", 0);
    rig.line.lost = 4;
    TEST_ASSERT_EQUAL(0, numberOf(rig.physical(), "lost_samples"));
    rig.line.lost = 6;
    TEST_ASSERT_EQUAL(2, numberOf(rig.physical(), "lost_samples"));
}

void test_json_centi_large_and_negative() {
    Json json;
    json.beginArray()
        .centi(1025)
        .centi(0)
        .centi(1234567890123LL)
        .centi(-1234567890123LL)
        .endArray();
    TEST_ASSERT_EQUAL_STRING("[10.25, 0.00, 12345678901.23, -12345678901.23]", json.text().c_str());
}

void test_json_centi_and_null() {
    Json json;
    json.beginArray().centi(2425).centi(1000).centi(5).centi(0).centi(-25).null().endArray();
    TEST_ASSERT_EQUAL_STRING("[24.25, 10.00, 0.05, 0.00, -0.25, null]", json.text().c_str());
}

// A rig whose decoder is fed with runs, as main.cpp does it, with a trace attached.
struct TraceRig : Rig {
    TraceRig() {
        dec.attachTrace(&trace);
        check.attachTrace(&trace);
        emu.execute("physical on", 0);
    }
    void line(const std::vector<Run>& runs, uint32_t nowMs) {
        std::vector<FrameShape> out;
        dec.feed(runs.data(), runs.size(), out);
        check.shapes(out, nowMs);
    }
    std::string traced() { return emu.execute("physical trace", 0); }

    LineTrace trace;
    LineDecoder dec;
};

static LineTiming shortStart() {  // 9 us: the decoder does not take it for a start pulse
    LineTiming t;
    t.startPulse = 9;
    return t;
}

static const char* const NO_CAPTURE = "OK {\"missed\": 0, \"captures\": []}";

void test_trace_is_empty_when_every_frame_is_measured() {
    TraceRig rig;
    rig.line(synthFrame(getFrame(), LineTiming{}), 0);
    frame(rig.check, getFrame(), 0);
    rig.check.poll(20);
    TEST_ASSERT_EQUAL_STRING(NO_CAPTURE, rig.traced().c_str());
}

void test_trace_keeps_the_runs_of_an_unmeasured_frame() {
    TraceRig rig;
    rig.line(synthFrame(getFrame(), shortStart()), 0);
    frame(rig.check, getFrame(), 0);
    rig.line({Run{0, 7}}, 3);  // comes while the frame is held
    rig.check.poll(5);
    TEST_ASSERT_EQUAL(1, numberOf(rig.physical(), "unmeasured"));
    rig.emu.execute("physical off", 6);  // the captures outlive it
    std::string answer = rig.traced();
    // 300 us high, the 9 us pulse, the 60 us gap, the start bit and the first bit (0) of 0x72.
    TEST_ASSERT_TRUE_MESSAGE(contains(answer, "\"runs\": [1200, -36, 240, -8, 4"), answer.c_str());
    TEST_ASSERT_TRUE_MESSAGE(contains(answer, "1200, -7]"), answer.c_str());
    TEST_ASSERT_EQUAL(7, numberOf(answer, "end_tick") - numberOf(answer, "held_tick"));
    TEST_ASSERT_TRUE(contains(answer, "\"in_frame\": false"));
    TEST_ASSERT_FALSE(contains(answer, "\"shape\""));
    TEST_ASSERT_EQUAL_STRING(NO_CAPTURE, rig.traced().c_str());  // read once
}

void test_trace_tells_an_abandoned_frame() {
    TraceRig rig;
    std::vector<Run> runs = {Run{1, 1200}, Run{0, 44}, Run{1, 20}, Run{0, 48}};
    LineTiming t;
    t.idleBefore = 10;  // 40 ticks: too short for the pulse that follows
    for (const Run& r : synthFrame(getFrame(), t)) {
        runs.push_back(r);
    }
    rig.line(runs, 0);
    frame(rig.check, getFrame(), 0);
    rig.check.poll(5);
    std::string answer = rig.traced();
    TEST_ASSERT_TRUE_MESSAGE(contains(answer,
                                      "[\"start\", 1200, 44], [\"abandoned\", 1200, 20], "
                                      "[\"ignored\", 1264, 20], [\"ignored\", 1352, 40]"),
                             answer.c_str());
}

void test_trace_is_bounded_and_counts_the_captures_it_misses() {
    TraceRig rig;
    rig.line(std::vector<Run>(5, Run{1, 9}), 0);
    std::vector<Run> many;
    for (uint32_t i = 0; i < LineTrace::RUNS + 100; ++i) {
        many.push_back(Run{static_cast<uint8_t>(i & 1), 2});
    }
    rig.line(many, 0);
    for (int i = 0; i < 3; ++i) {
        frame(rig.check, getFrame(), 0);
    }
    rig.line(many, 1);  // the runs around the frames are overwritten: the oldest ones are given
    rig.check.poll(5);
    std::string answer = rig.traced();
    TEST_ASSERT_EQUAL(1, numberOf(answer, "missed"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "held_tick"));
    TEST_ASSERT_EQUAL(2 * LineTrace::RUNS, numberOf(answer, "end_tick"));
}

void test_trace_is_cleared_by_reset_and_unknown_when_not_attached() {
    TraceRig rig;
    frame(rig.check, getFrame(), 0);
    rig.check.poll(5);
    rig.emu.execute("reset", 6);
    TEST_ASSERT_EQUAL_STRING(NO_CAPTURE, rig.traced().c_str());
    TEST_ASSERT_TRUE(contains(rig.emu.execute("physical trace now", 6), "ERR wrong number"));
    Rig bare;
    TEST_ASSERT_TRUE(contains(bare.emu.execute("physical trace", 0), "ERR unknown physical"));
}

void test_trace_keeps_a_dropped_frame_and_its_cause() {
    TraceRig rig;
    LineTiming t;
    t.endPulse = -1;  // no end pulse: the receiver gives up, `timeout`
    rig.line(synthFrame(getFrame(), t), 0);
    TEST_ASSERT_EQUAL_STRING(NO_CAPTURE, rig.traced().c_str());  // not judged by a frame yet
    frame(rig.check, getFrame(), 1);
    std::string counters = rig.physical();
    TEST_ASSERT_EQUAL_MESSAGE(1, numberOf(counters, "timeout"), counters.c_str());
    std::string answer = rig.traced();
    TEST_ASSERT_TRUE_MESSAGE(contains(answer, "\"why\": \"timeout\", \"frame\": \"726c0401ee"),
                             answer.c_str());
    TEST_ASSERT_TRUE_MESSAGE(contains(answer, "\"runs\": [1200, -44, 240, -8, 4"), answer.c_str());
    TEST_ASSERT_TRUE_MESSAGE(contains(answer, "[\"shape\", 1200, 16]"), answer.c_str());
}

void test_trace_keeps_a_drop_no_frame_came_for() {
    TraceRig rig;
    LineTiming t;
    t.endPulse = -1;
    rig.line(synthFrame(getFrame(), t), 0);
    rig.check.poll(11);  // the verdict expires
    std::string answer = rig.traced();
    TEST_ASSERT_TRUE_MESSAGE(contains(answer, "\"why\": \"timeout\", \"frame\": \"726c0401\""),
                             answer.c_str());
}

void test_a_sent_frame_the_line_carries_is_not_garbled() {
    TraceRig rig;
    const Bytes own = getFrame(0x00);
    rig.check.sending(own.data(), own.size());
    TEST_ASSERT_FALSE(rig.check.seen());
    rig.line(synthFrame(own, LineTiming{}), 0);
    TEST_ASSERT_TRUE(rig.check.seen());
    rig.check.sent();
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(1, numberOf(answer, "sent"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "garbled"));
    TEST_ASSERT_EQUAL_STRING(NO_CAPTURE, rig.traced().c_str());
}

// The emulator starts to send 20 us after the start pulse of the board: the line is low when either
// of them pulls it low, and neither frame can be read.
void test_two_frames_at_once_are_garbled_and_counted_nowhere_else() {
    TraceRig rig;
    const Bytes own = getFrame(0x00);
    std::vector<uint8_t> level;
    auto add = [&level](const std::vector<Run>& runs, size_t at) {
        for (const Run& r : runs) {
            for (uint32_t i = 0; i < r.ticks; ++i, ++at) {
                if (at >= level.size()) {
                    level.resize(at + 1, LINE_BIT);
                }
                if (r.level == 0) {
                    level[at] = 0;
                }
            }
        }
    };
    add(synthFrame(getFrame(), LineTiming{}), 0);
    add(synthFrame(own, LineTiming{}), 80);
    RunExtractor extractor;
    std::vector<Run> runs;
    extractor.feed(level.data(), level.size(), runs);
    rig.check.sending(own.data(), own.size());
    rig.line(runs, 0);
    rig.check.sent();
    rig.check.poll(20);
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL_MESSAGE(1, numberOf(answer, "garbled"), answer.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(0, numberOf(answer, "frames"), answer.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(0, numberOf(answer, "unmeasured"), answer.c_str());
    std::string trace = rig.traced();
    TEST_ASSERT_TRUE_MESSAGE(contains(trace, "\"why\": \"garbled\""), trace.c_str());
    TEST_ASSERT_TRUE_MESSAGE(contains(trace, "[\"sent\", 0, 16]"), trace.c_str());
}

void test_pending_tells_what_is_not_counted_yet() {
    TraceRig rig;
    frame(rig.check, getFrame(), 0);  // no shape yet
    std::string answer = rig.physical();
    TEST_ASSERT_EQUAL(1, numberOf(answer, "pending"));
    TEST_ASSERT_EQUAL(0, numberOf(answer, "frames"));
    rig.line(synthFrame(getFrame(), LineTiming{}), 1);
    answer = rig.physical();
    TEST_ASSERT_EQUAL(0, numberOf(answer, "pending"));
    TEST_ASSERT_EQUAL(1, numberOf(answer, "frames"));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_off_delivers_at_once);
    RUN_TEST(test_on_accepted_frame_answers);
    RUN_TEST(test_on_dropped_frame_not_answered);
    RUN_TEST(test_frame_before_shape_is_held_then_delivered);
    RUN_TEST(test_held_frame_times_out_unmeasured);
    RUN_TEST(test_own_frames_not_counted);
    RUN_TEST(test_out_of_spec_counts_784_after_column);
    RUN_TEST(test_spec_frame_has_no_deviation_and_a_missing_end_counts_both);
    RUN_TEST(test_frame_gap_only_between_two_command_frames);
    RUN_TEST(test_smallest_gap_between_two_command_frames);
    RUN_TEST(test_byte_gap_counts_past_80_us);
    RUN_TEST(test_would_panic_is_counted);
    RUN_TEST(test_physical_reads_and_clears);
    RUN_TEST(test_lost_samples_are_counted_since_the_previous_read);
    RUN_TEST(test_hello_has_capability);
    RUN_TEST(test_core_without_a_check_answers_unknown_command);
    RUN_TEST(test_settings_range);
    RUN_TEST(test_off_and_reset_release_held_frames);
    RUN_TEST(test_physical_while_off_answers_zero_counters);
    RUN_TEST(test_on_twice_keeps_one_start);
    RUN_TEST(test_old_verdicts_are_forgotten);
    RUN_TEST(test_json_centi_and_null);
    RUN_TEST(test_json_centi_large_and_negative);
    RUN_TEST(test_expired_drop_verdict_is_counted);
    RUN_TEST(test_expired_would_panic_verdict_is_counted);
    RUN_TEST(test_a_verdict_taken_by_a_frame_is_counted_once);
    RUN_TEST(test_lost_samples_never_underflow);
    RUN_TEST(test_trace_is_empty_when_every_frame_is_measured);
    RUN_TEST(test_trace_keeps_the_runs_of_an_unmeasured_frame);
    RUN_TEST(test_trace_tells_an_abandoned_frame);
    RUN_TEST(test_trace_keeps_a_dropped_frame_and_its_cause);
    RUN_TEST(test_trace_keeps_a_drop_no_frame_came_for);
    RUN_TEST(test_a_sent_frame_the_line_carries_is_not_garbled);
    RUN_TEST(test_two_frames_at_once_are_garbled_and_counted_nowhere_else);
    RUN_TEST(test_pending_tells_what_is_not_counted_yet);
    RUN_TEST(test_trace_is_bounded_and_counts_the_captures_it_misses);
    RUN_TEST(test_trace_is_cleared_by_reset_and_unknown_when_not_attached);
    return UNITY_END();
}
