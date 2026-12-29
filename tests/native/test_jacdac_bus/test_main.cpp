// SPDX-License-Identifier: GPL-3.0-or-later
// Jacdac bus: receiving, device table, registers, events. Ported from
// test_jacdac_bus_mock.py (micropython-steami-lib).

#include <string.h>
#include <unity.h>

#include <random>
#include <string>
#include <vector>

#include "JacdacBus.h"
#include "JacdacFrame.h"
#include "fake_jacdac_line.h"
#include "jacdac_bench_frames.h"

constexpr uint32_t LED = 0x1609D4F0;
constexpr uint32_t LIGHT_LEVEL = 0x17DC9A1C;
constexpr uint32_t BUTTON = 0x1473A263;
constexpr const char* SHUTDOWN = "155904055ac9a41faaaaaaaa003d8000";

void setUp() {
    millisClock() = 1000;
}
void tearDown() {}

static std::string hexId(const JacdacDevice& d) {
    static const char* digits = "0123456789abcdef";
    std::string s;
    for (uint8_t b : d.id) {
        s += digits[b >> 4];
        s += digits[b & 0x0F];
    }
    return s;
}

static const JacdacDevice& plugged(JacdacBus& bus, FakeJacdacLine& line, FakeJacdacDevice& d) {
    line.plug(d);
    bus.poll();
    for (size_t i = 0; i < bus.deviceCount(); i++) {
        if (memcmp(bus.device(i).id, d.id.data(), 8) == 0) {
            return bus.device(i);
        }
    }
    TEST_FAIL_MESSAGE("device not in the table");
    return bus.device(0);
}

struct Seen {
    std::vector<uint8_t> codes;
    std::vector<Bytes> payloads;
};

static void record(void* ctx, uint8_t code, const uint8_t* payload, uint8_t len) {
    Seen* seen = static_cast<Seen*>(ctx);
    seen->codes.push_back(code);
    seen->payloads.emplace_back(payload, payload + len);
}

static void test_send_writes_the_packed_frame() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(bus, line, ring);
    uint8_t value = 0x20;
    bus.command(d, 1, 0x2001, &value, 1);
    uint8_t expected[32];
    size_t n = jacdacPackFrame(expected, sizeof(expected), ring.id.data(), JACDAC_CMD_FLAG, 1,
                               0x2001, &value, 1);
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(n, line.sent[0].size());
    TEST_ASSERT_EQUAL_MEMORY(expected, line.sent[0].data(), n);
}

static void test_send_waits_for_a_frame_being_received() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(bus, line, ring);
    delay(5);  // nothing on the line for long enough: only the frame being received holds it
    line.receivingFor = 2;
    line.receivingCalls = 0;
    bus.command(d, 0, 0x81);
    TEST_ASSERT_EQUAL_INT(3, line.receivingCalls);
    line.receivingFor = 100;  // a line that never gets quiet: sent after 10 looks anyway
    line.receivingCalls = 0;
    bus.command(d, 0, 0x81);
    TEST_ASSERT_EQUAL_INT(JACDAC_BUSY_TRIES, line.receivingCalls);
    TEST_ASSERT_EQUAL_INT(10, JACDAC_BUSY_TRIES);
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
}

// Real modules restart when a frame starts less than 1 ms after the end of another one
// (bench of 2026-12-27, issue #656).
static void test_a_frame_starts_1_ms_after_the_frame_sent_before() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(bus, line, ring);
    delay(5);
    bus.command(d, 0, 0x81);
    bus.command(d, 0, 0x81);
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
    TEST_ASSERT_EQUAL_UINT32(JACDAC_APART_US, line.sentAt[1] - line.endedAt[0]);
}

// Without the echo, only what the bus noted when its own frame ended keeps the next one away.
static void test_the_bus_remembers_the_end_of_its_own_frame() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(bus, line, ring);
    delay(5);
    line.echo = false;
    bus.command(d, 0, 0x81);
    bus.command(d, 0, 0x81);
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
    TEST_ASSERT_EQUAL_UINT32(JACDAC_APART_US, line.sentAt[1] - line.endedAt[0]);
}

// A module may start a frame during the wait of 1 ms: the bus looks at the line again after it.
static void test_the_bus_looks_again_after_the_wait_of_1_ms() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(bus, line, ring);
    delay(5);
    bus.command(d, 0, 0x81);
    line.receivingSkip = 1;  // free at the first look, a frame arriving at the second
    line.receivingFor = 1;
    line.receivingCalls = 0;
    bus.command(d, 0, 0x81);
    TEST_ASSERT_EQUAL_INT(3, line.receivingCalls);
    TEST_ASSERT_EQUAL_UINT32(JACDAC_APART_US + JACDAC_BUSY_WAIT_US,
                             line.sentAt[1] - line.endedAt[0]);
}

// After a frame of a module the board sends at once, as it always did: on the real kit B, a
// wait there (0.3, 1 or 2 ms after the frames read) makes the Haptic restart three times more
// (bench of 2026-12-27, issue #656). Only the frames of the board itself are kept apart.
static void test_a_frame_goes_out_at_once_after_a_frame_of_a_module() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(bus, line, ring);
    delay(5);
    line.inject(ring.announce());  // a module speaks: the bus reads it on its way to sending
    const uint32_t heard = micros();
    bus.command(d, 0, 0x81);
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    TEST_ASSERT_EQUAL_UINT32(heard, line.sentAt[0]);
}

static void test_a_frame_goes_out_at_once_on_a_line_at_rest() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(bus, line, ring);
    delay(5);
    const uint32_t now = micros();
    bus.command(d, 0, 0x81);
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    TEST_ASSERT_EQUAL_UINT32(now, line.sentAt[0]);
}

// The port asks for a window of silence before a frame (JACDAC_QUIET_US): the fake line plays
// it with the same rule as the board, on a line told by its timeline.
constexpr uint32_t QUIET_WINDOW_US = 100;
constexpr uint32_t START_PULSE_US = 12;
constexpr uint32_t LONGEST_START_GAP_US = 89;  // the specification: 60 to 89 us

static void test_a_frame_goes_out_once_the_line_stayed_quiet() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(bus, line, ring);
    delay(5);
    line.timed = true;
    line.quietUs = QUIET_WINDOW_US;
    const uint32_t now = micros();
    bus.command(d, 0, 0x81);
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    TEST_ASSERT_UINT32_WITHIN(3, QUIET_WINDOW_US + 2, line.sentAt[0] - now);
}

static void test_a_frame_of_a_module_starting_in_the_window_holds_the_send() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(bus, line, ring);
    delay(5);
    line.timed = true;
    line.quietUs = QUIET_WINDOW_US;
    const FakeJacdacTraffic frame = {micros() + 30, LONGEST_START_GAP_US, 20};
    line.traffic.push_back(frame);
    bus.command(d, 0, 0x81);
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    const uint32_t after = line.sentAt[0] - frame.end();
    TEST_ASSERT_LESS_THAN_UINT32(0x80000000, after);  // not before the end of that frame
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(QUIET_WINDOW_US, after);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(QUIET_WINDOW_US + JACDAC_BUSY_WAIT_US + 5, after);
}

// The hole the window closes: the start pulse of a module ended just before the look, its first
// byte is still 89 us away, and the USART is not busy yet.
static void test_the_start_gap_of_a_module_holds_the_send() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(bus, line, ring);
    delay(5);
    line.timed = true;
    line.quietUs = QUIET_WINDOW_US;
    const FakeJacdacTraffic frame = {micros() - START_PULSE_US, LONGEST_START_GAP_US, 20};
    line.traffic.push_back(frame);
    bus.command(d, 0, 0x81);
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    const uint32_t after = line.sentAt[0] - frame.end();
    TEST_ASSERT_LESS_THAN_UINT32(0x80000000, after);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(QUIET_WINDOW_US, after);
}

// A window of 0 is the look of before: only a byte being received holds the frame, so the board
// starts in the start gap of the module.
static void test_without_the_window_the_start_gap_is_not_seen() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(bus, line, ring);
    delay(5);
    line.timed = true;
    line.quietUs = 0;
    const uint32_t now = micros();
    line.traffic.push_back({now - START_PULSE_US, LONGEST_START_GAP_US, 20});
    bus.command(d, 0, 0x81);
    TEST_ASSERT_EQUAL_UINT32(now, line.sentAt[0]);
    line.traffic.clear();  // and a byte being received still holds it
    delay(5);
    const FakeJacdacTraffic frame = {micros() - 150, LONGEST_START_GAP_US, 20};
    line.traffic.push_back(frame);
    bus.command(d, 0, 0x81);
    TEST_ASSERT_LESS_THAN_UINT32(0x80000000, line.sentAt[1] - frame.end());
}

static void test_frames_stay_1_ms_apart_across_the_wrap_of_the_clock() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(bus, line, ring);
    delay(5);
    microsClock() = 0xFFFFFE00;  // wraps in 512 us
    bus.command(d, 0, 0x81);
    bus.command(d, 0, 0x81);
    bus.command(d, 0, 0x81);
    TEST_ASSERT_EQUAL_UINT(3, line.sent.size());
    TEST_ASSERT_TRUE(line.sentAt[2] < line.sentAt[0]);  // the clock did wrap
    TEST_ASSERT_EQUAL_UINT32(JACDAC_APART_US, line.sentAt[1] - line.endedAt[0]);
    TEST_ASSERT_EQUAL_UINT32(JACDAC_APART_US, line.sentAt[2] - line.endedAt[1]);
}

static void test_poll_fills_the_table_from_bench_announces() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    line.inject(jacdacHex(JACDAC_BENCH_RING));
    line.inject(jacdacHex(JACDAC_BENCH_LIGHT));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(2, bus.deviceCount());
    const JacdacDevice& ring = bus.device(0);
    const JacdacDevice& light = bus.device(1);
    TEST_ASSERT_EQUAL_STRING("943aa9036cc36b98", hexId(ring).c_str());
    TEST_ASSERT_EQUAL_UINT8(1, ring.serviceCount);
    TEST_ASSERT_EQUAL_HEX32(LED, ring.services[0]);
    TEST_ASSERT_EQUAL_UINT8(15, ring.restarts);
    TEST_ASSERT_EQUAL_STRING("e031165675cb77ef", hexId(light).c_str());
    TEST_ASSERT_EQUAL_HEX32(LIGHT_LEVEL, light.services[0]);
    TEST_ASSERT_EQUAL_UINT8(15, light.restarts);
    TEST_ASSERT_EQUAL_INT(1, ring.index(LED));
    TEST_ASSERT_EQUAL_INT(-1, ring.index(LIGHT_LEVEL));
}

static void test_frame_split_across_polls_is_kept() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    Bytes data = jacdacHex(JACDAC_BENCH_RING);
    line.inject(Bytes(data.begin(), data.begin() + 10));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(0, bus.deviceCount());
    line.inject(Bytes(data.begin() + 10, data.end()), false);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
}

static void test_frame_split_across_three_reads() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    line.readChunk = 9;  // a 24-byte frame (and its break byte) in three reads
    line.inject(jacdacHex(JACDAC_BENCH_RING));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
}

static void test_noise_and_bad_crc_are_skipped() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    std::mt19937 rng(770);
    Bytes noise;
    for (int k = 0; k < 500; k++) {
        noise.push_back(static_cast<uint8_t>(rng()));
    }
    line.inject(noise);
    Bytes flipped = jacdacHex(JACDAC_BENCH_RING);
    flipped[20] ^= 1;
    line.inject(flipped);
    line.inject(jacdacHex(JACDAC_BENCH_LIGHT));
    for (int k = 0; k < 3; k++) {
        bus.poll();
    }
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
    TEST_ASSERT_EQUAL_STRING("e031165675cb77ef", hexId(bus.device(0)).c_str());
}

static void test_receive_buffer_stays_bounded() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    std::mt19937 rng(771);
    for (int k = 0; k < 100; k++) {
        Bytes noise;
        for (int j = 0; j < 100; j++) {
            noise.push_back(static_cast<uint8_t>(rng()));
        }
        line.inject(noise, false);
        bus.poll();
    }
    line.inject(jacdacHex(JACDAC_BENCH_LIGHT));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());  // still decoding after 10,000 noise bytes
}

static void test_own_echo_is_not_an_announce() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    JacdacDevice self = {};
    memcpy(self.id, fakeJacdacHex("0102030405060708").data(), 8);
    uint8_t payload[8] = {};
    bus.command(self, 0, 0x0000, payload, sizeof(payload));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(0, bus.deviceCount());
}

static void test_power_shutdown_frame_is_ignored() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    line.inject(fakeJacdacHex(SHUTDOWN));
    line.inject(jacdacHex(JACDAC_BENCH_LIGHT));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
    TEST_ASSERT_EQUAL_STRING("e031165675cb77ef", hexId(bus.device(0)).c_str());
    TEST_ASSERT_EQUAL_UINT(0, line.sent.size());
}

static void test_device_gone_after_2_s() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice light("e031165675cb77ef", {LIGHT_LEVEL});
    line.plug(light);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
    line.unplug(light);
    delay(2001);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(0, bus.deviceCount());
}

static void test_device_kept_while_it_announces() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice light("e031165675cb77ef", {LIGHT_LEVEL});
    line.plug(light);
    for (int k = 0; k < 10; k++) {
        delay(500);
        bus.poll();
    }
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
}

static void test_millis_wrap_keeps_devices() {
    millisClock() = 0xFFFFFF00u;
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice light("e031165675cb77ef", {LIGHT_LEVEL});
    line.plug(light);
    bus.poll();
    line.unplug(light);
    delay(1000);  // past the wrap
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
    delay(1100);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(0, bus.deviceCount());
}

static void test_start_broadcasts_services_and_waits() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    ring.answersServices = true;
    line.devices.push_back(&ring);
    ring.announced = true;  // announced just before: next one in 500 ms
    ring.lastAnnounce = millis();
    uint32_t t0 = millis();
    bus.start();
    TEST_ASSERT_TRUE(bus.started());
    TEST_ASSERT_EQUAL_UINT(3, line.sent.size());  // the request, then two client announces
    Bytes expected = fakeJacdacFrame(fakeJacdacHex("00000000aaaaaaaa"), 0x05, 0x3D, 0x0000);
    TEST_ASSERT_EQUAL_UINT(expected.size(), line.sent[0].size());
    TEST_ASSERT_EQUAL_MEMORY(expected.data(), line.sent[0].data(), expected.size());
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
    TEST_ASSERT_TRUE(millis() - t0 >= JACDAC_DISCOVERY_MS);
    TEST_ASSERT_EQUAL_UINT32(600, JACDAC_DISCOVERY_MS);
}

static void test_get_returns_the_report() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x00, 0x80});
    const JacdacDevice& light = plugged(bus, line, fake);
    uint8_t out[8];
    uint8_t len = sizeof(out);
    TEST_ASSERT_TRUE(bus.get(light, 1, 0x101, out, len));
    TEST_ASSERT_EQUAL_UINT8(2, len);
    TEST_ASSERT_EQUAL_HEX8(0x00, out[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80, out[1]);
}

// A reply longer than the norm allows (frame of 252 bytes, right CRC) would not fit the buffer
// of the reply: the frame is dropped, the get fails, and the bus still works after it.
static void test_get_drops_a_reply_longer_than_the_norm() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, Bytes(248, 0xEE));
    fake.reg(0x102, {0x12});
    const JacdacDevice& light = plugged(bus, line, fake);
    uint8_t out[8];
    uint8_t len = sizeof(out);
    TEST_ASSERT_FALSE(bus.get(light, 1, 0x101, out, len));
    const JacdacDevice* again = bus.find(fake.id.data());
    TEST_ASSERT_NOT_NULL(again);
    delay(600);  // its next announce: no longer mute
    bus.poll();
    len = sizeof(out);
    TEST_ASSERT_TRUE(bus.get(*bus.find(fake.id.data()), 1, 0x102, out, len));
    TEST_ASSERT_EQUAL_UINT8(1, len);
    TEST_ASSERT_EQUAL_HEX8(0x12, out[0]);
}

static void test_get_ignores_own_echo() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    const JacdacDevice& light = plugged(bus, line, fake);
    fake.silent = true;
    uint8_t out[8];
    uint8_t len = sizeof(out);
    TEST_ASSERT_FALSE(bus.get(light, 1, 0x101, out, len));
}

static void test_get_times_out_within_budget() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    const JacdacDevice& light = plugged(bus, line, fake);
    fake.silent = true;
    uint32_t t0 = millis();
    uint8_t out[8];
    uint8_t len = sizeof(out);
    TEST_ASSERT_FALSE(bus.get(light, 1, 0x101, out, len));
    TEST_ASSERT_TRUE(millis() - t0 <= 3 * 30 + 1);
    TEST_ASSERT_EQUAL_UINT(3, line.sent.size());
    // Mute until its next announce: one try only.
    TEST_ASSERT_FALSE(bus.get(bus.device(0), 1, 0x101, out, len));
    TEST_ASSERT_EQUAL_UINT(4, line.sent.size());
}

/// The first byte of a register, -1 without an answer.
static int got(JacdacBus& bus, const JacdacDevice& d, uint8_t index, uint16_t reg) {
    uint8_t out[8] = {};
    uint8_t len = sizeof(out);
    return bus.get(d, index, reg, out, len) && len > 0 ? out[0] : -1;
}

// -- a start gap stretched by an interrupt of the sketch: real modules ignore the frame (#660)

static void test_a_port_tells_no_stretched_gap_by_default() {
    FakeJacdacLine line;
    JacdacPort& port = line;
    TEST_ASSERT_FALSE(port.stretched());
    uint8_t frame[4] = {0};
    port.send(frame, sizeof(frame));
    TEST_ASSERT_FALSE(port.stretched());
}

// The port of the board takes micros() at the end of the start pulse and when the bytes start.
static void test_a_start_gap_is_stretched_past_its_slack() {
    TEST_ASSERT_EQUAL_UINT32(60, JACDAC_GAP_US);
    TEST_ASSERT_EQUAL_UINT32(40, JACDAC_GAP_SLACK_US);
    TEST_ASSERT_FALSE(jacdacGapStretched(1000, 1060));
    TEST_ASSERT_FALSE(jacdacGapStretched(1000, 1100));  // the slack: what the port itself adds
    TEST_ASSERT_TRUE(jacdacGapStretched(1000, 1101));
    TEST_ASSERT_TRUE(jacdacGapStretched(1000, 1210));  // seen on the bench
    // micros() wraps every 71 minutes: the gap is still right across the wrap.
    TEST_ASSERT_FALSE(jacdacGapStretched(0xFFFFFFF0, 0x00000030));  // 64 us
    TEST_ASSERT_TRUE(jacdacGapStretched(0xFFFFFFF0, 0x000000C2));   // 210 us
}

// The port of the board reads the end of the start pulse with interrupts off. micros() is then
// 1000 us late when the system tick wraps under the pulse: its interrupt waits, the milliseconds
// are not counted yet and the counter has started again. The port counts the waiting tick.
static void test_a_tick_that_waits_is_counted_in_the_time_of_a_gap() {
    const uint32_t load = 31999;  // 32 MHz: 32000 counts a millisecond, counted down
    TEST_ASSERT_EQUAL_UINT32(5000, jacdacTickMicros(5, 32000, load, false));
    TEST_ASSERT_EQUAL_UINT32(5250, jacdacTickMicros(5, 24000, load, false));
    TEST_ASSERT_EQUAL_UINT32(5999, jacdacTickMicros(5, 32, load, false));
    // The tick wrapped 11 us ago and its interrupt waits: millisecond 6, not 5.
    TEST_ASSERT_EQUAL_UINT32(6011, jacdacTickMicros(5, 32000 - 352, load, true));
    // The pulse ends there and the bytes start 64 us later, the tick counted: not stretched.
    const uint32_t pulseEnd = jacdacTickMicros(5, 32000 - 352, load, true);
    const uint32_t firstByte = jacdacTickMicros(6, 32000 - 2400, load, false);
    TEST_ASSERT_EQUAL_UINT32(64, firstByte - pulseEnd);
    TEST_ASSERT_FALSE(jacdacGapStretched(pulseEnd, firstByte));
    // At 64 MHz, and across the wrap of the microseconds.
    TEST_ASSERT_EQUAL_UINT32(5500, jacdacTickMicros(5, 32000, 63999, false));
    TEST_ASSERT_EQUAL_UINT32(704, jacdacTickMicros(4294967, 64000, 63999, true));
}

// A bus without a port sends nothing, so it has no port to ask about a gap.
static void test_get_and_set_fail_without_a_port() {
    JacdacBus bus;
    const JacdacDevice nobody = {};
    TEST_ASSERT_EQUAL_INT(-1, got(bus, nobody, 1, 0x101));
    const uint8_t value = 1;
    TEST_ASSERT_FALSE(bus.set(nobody, 1, 0x01, &value, 1));
}

// What happens to each frame the board sends, in order. Past the end of the script: HEARD.
enum Gap : uint8_t {
    HEARD,      // the modules get the frame
    LOST,       // no module gets it, and its start gap was right
    STRETCHED,  // no module gets it: an interrupt stretched its start gap
    SLOW,       // its start gap was stretched, and the modules get it all the same
};

/// A line whose port tells, as the port of the board does, whether the start gap of the last
/// frame sent was stretched.
class StretchingLine : public FakeJacdacLine {
   public:
    std::deque<Gap> script;

    void send(const uint8_t* frame, size_t n) override {
        _last = HEARD;
        if (!script.empty()) {
            _last = script.front();
            script.pop_front();
        }
        std::vector<FakeJacdacDevice*> deaf;
        const bool dropped = _last == LOST || _last == STRETCHED;
        if (dropped) {
            deaf.swap(devices);
        }
        FakeJacdacLine::send(frame, n);
        if (dropped) {
            deaf.swap(devices);
        }
    }

    bool stretched() override { return _last == STRETCHED || _last == SLOW; }

   private:
    Gap _last = HEARD;
};

static void test_get_sends_again_a_frame_whose_start_gap_was_stretched() {
    StretchingLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x00, 0x80}).reg(0x102, {0x12});
    const JacdacDevice& light = plugged(bus, line, fake);
    // One stretched frame is not counted: the fourth frame is the third try.
    line.script = {STRETCHED, LOST, LOST, HEARD};
    TEST_ASSERT_EQUAL_INT(0x00, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(4, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(4, line.gets(0x101));
    TEST_ASSERT_FALSE(light.mute);
    // Two of them: the fifth frame is the third try.
    line.script = {LOST, STRETCHED, LOST, STRETCHED, HEARD};
    TEST_ASSERT_EQUAL_INT(0x12, got(bus, light, 1, 0x102));
    TEST_ASSERT_EQUAL_UINT(5, line.gets(0x102));
    TEST_ASSERT_FALSE(light.mute);
}

static void test_get_makes_three_tries_when_no_start_gap_was_stretched() {
    StretchingLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x00, 0x80});
    const JacdacDevice& light = plugged(bus, line, fake);
    line.script = {LOST, LOST, LOST, LOST, LOST};
    const uint32_t t0 = millis();
    TEST_ASSERT_EQUAL_INT(-1, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(JACDAC_RETRIES + 1, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(3, line.sent.size());
    TEST_ASSERT_TRUE(millis() - t0 <= 3 * JACDAC_TIMEOUT_MS + 1);
    TEST_ASSERT_TRUE(light.mute);
}

static void test_get_makes_two_more_tries_at_most_for_stretched_start_gaps() {
    StretchingLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x00, 0x80});
    const JacdacDevice& light = plugged(bus, line, fake);
    line.script = std::deque<Gap>(10, STRETCHED);
    const uint32_t t0 = millis();
    TEST_ASSERT_EQUAL_INT(-1, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(JACDAC_RETRIES + 1 + JACDAC_EXTRA_TRIES, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(5, line.sent.size());
    TEST_ASSERT_TRUE(millis() - t0 <= 5 * JACDAC_TIMEOUT_MS + 1);
    TEST_ASSERT_TRUE(light.mute);
}

// The module took the frame after all: nothing to send again.
static void test_get_sends_once_when_a_stretched_frame_is_answered() {
    StretchingLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x00, 0x80});
    const JacdacDevice& light = plugged(bus, line, fake);
    line.script = {SLOW};
    TEST_ASSERT_EQUAL_INT(0x00, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
}

// The port tells about the last frame it sent. Another frame may leave during the wait for the
// answer (an event handler that writes, for example): the bus asks the port right after its
// own frame.
static void test_get_asks_the_port_about_its_own_frame() {
    StretchingLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x00, 0x80});
    const JacdacDevice& light = plugged(bus, line, fake);
    const Bytes other = fakeJacdacFrame(fakeJacdacHex("0102030405060708"), 0x01, 1, 0x0080);
    bool done = false;
    line.onRead = [&] {
        if (!done && line.gets(0x101) == 1) {  // during the wait for the first answer
            done = true;
            line.send(other.data(), other.size());
        }
    };
    line.script = {STRETCHED, HEARD, LOST, LOST, HEARD};  // the second one is `other`
    TEST_ASSERT_EQUAL_INT(0x00, got(bus, light, 1, 0x101));
    TEST_ASSERT_TRUE(done);
    TEST_ASSERT_EQUAL_UINT(4, line.gets(0x101));
}

// As for a get: the port is asked right after the frame of the set, before the wait.
static void test_set_asks_the_port_about_its_own_frame() {
    StretchingLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("943aa9036cc36b98", {LED});
    const JacdacDevice& ring = plugged(bus, line, fake);
    const Bytes other = fakeJacdacFrame(fakeJacdacHex("0102030405060708"), 0x01, 1, 0x0080);
    bool done = false;
    line.onRead = [&] {
        if (!done && line.sent.size() == 1) {  // during the wait for the first acknowledgement
            done = true;
            line.send(other.data(), other.size());
        }
    };
    uint8_t value = 0x1A;
    line.script = {STRETCHED, HEARD, LOST, LOST, HEARD};  // the second one is `other`
    TEST_ASSERT_TRUE(bus.set(ring, 1, 0x01, &value, 1));
    TEST_ASSERT_TRUE(done);
    TEST_ASSERT_EQUAL_UINT(5, line.sent.size());  // four frames of the set, and `other`
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
    TEST_ASSERT_FALSE(ring.mute);
}

// An acknowledged command keeps its three tries and no more: sent again after a stretched gap,
// it could be run twice by a module that took the first frame and lost its acknowledgement.
static void test_an_acknowledged_command_gets_no_extra_try() {
    StretchingLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("943aa9036cc36b98", {LED});
    const JacdacDevice& ring = plugged(bus, line, fake);
    // The fourth frame would be the try in more: it is not sent.
    line.script = {STRETCHED, LOST, LOST, HEARD};
    const uint32_t t0 = millis();
    TEST_ASSERT_FALSE(bus.set(ring, 1, 0x0081, nullptr, 0, 0));
    TEST_ASSERT_EQUAL_UINT(JACDAC_RETRIES + 1, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(3, line.sent.size());
    TEST_ASSERT_TRUE(millis() - t0 <= 3 * JACDAC_TIMEOUT_MS + 1);
    TEST_ASSERT_EQUAL_UINT(0, fake.commands.size());
    // The module is mute from now: a single try, stretched or not.
    TEST_ASSERT_TRUE(ring.mute);
    line.script = {STRETCHED};
    TEST_ASSERT_FALSE(bus.set(ring, 1, 0x0081, nullptr, 0, 0));
    TEST_ASSERT_EQUAL_UINT(4, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(0, fake.commands.size());
    // A frame the module gets is acknowledged, as before.
    TEST_ASSERT_TRUE(bus.set(ring, 1, 0x0081, nullptr, 0, 0));
    TEST_ASSERT_EQUAL_UINT(5, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(1, fake.commands.size());
}

static void test_set_sends_again_a_frame_whose_start_gap_was_stretched() {
    StretchingLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("943aa9036cc36b98", {LED});
    const JacdacDevice& ring = plugged(bus, line, fake);
    uint8_t value = 0x1A;
    line.script = {STRETCHED, LOST, LOST, HEARD};
    TEST_ASSERT_TRUE(bus.set(ring, 1, 0x01, &value, 1));
    TEST_ASSERT_EQUAL_UINT(4, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
    TEST_ASSERT_FALSE(ring.mute);
    value = 0x2B;
    line.script = {LOST, STRETCHED, LOST, STRETCHED, HEARD};
    TEST_ASSERT_TRUE(bus.set(ring, 1, 0x01, &value, 1));
    TEST_ASSERT_EQUAL_UINT(9, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(2, fake.writes.size());
    TEST_ASSERT_EQUAL_HEX8(0x2B, std::get<2>(fake.writes[1])[0]);
    TEST_ASSERT_FALSE(ring.mute);
}

static void test_set_makes_three_tries_when_no_start_gap_was_stretched() {
    StretchingLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("943aa9036cc36b98", {LED});
    const JacdacDevice& ring = plugged(bus, line, fake);
    uint8_t value = 0x1A;
    line.script = {LOST, LOST, LOST, LOST, LOST};
    const uint32_t t0 = millis();
    TEST_ASSERT_FALSE(bus.set(ring, 1, 0x01, &value, 1));
    TEST_ASSERT_EQUAL_UINT(JACDAC_RETRIES + 1, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(3, line.sent.size());
    TEST_ASSERT_TRUE(millis() - t0 <= 3 * JACDAC_TIMEOUT_MS + 1);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    TEST_ASSERT_TRUE(ring.mute);
}

static void test_set_makes_two_more_tries_at_most_for_stretched_start_gaps() {
    StretchingLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("943aa9036cc36b98", {LED});
    const JacdacDevice& ring = plugged(bus, line, fake);
    uint8_t value = 0x1A;
    line.script = std::deque<Gap>(10, STRETCHED);
    const uint32_t t0 = millis();
    TEST_ASSERT_FALSE(bus.set(ring, 1, 0x01, &value, 1));
    TEST_ASSERT_EQUAL_UINT(JACDAC_RETRIES + 1 + JACDAC_EXTRA_TRIES, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(5, line.sent.size());
    TEST_ASSERT_TRUE(millis() - t0 <= 5 * JACDAC_TIMEOUT_MS + 1);
    TEST_ASSERT_TRUE(ring.mute);
}

// A mute module, probably unplugged, keeps its single try. A frame it could not take is still
// sent again: that one tells nothing about the module.
static void test_a_mute_module_gets_one_try_and_the_stretched_frames_again() {
    StretchingLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x00, 0x80}).reg(0x102, {0x12});
    const JacdacDevice& light = plugged(bus, line, fake);
    TEST_ASSERT_EQUAL_INT(-1, got(bus, light, 1, 0x1FF));  // a register it lacks: mute from now
    TEST_ASSERT_TRUE(light.mute);
    size_t sent = line.sent.size();
    line.script = {LOST, HEARD};
    TEST_ASSERT_EQUAL_INT(-1, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(sent + 1, line.sent.size());
    sent = line.sent.size();
    line.script = std::deque<Gap>(10, STRETCHED);
    TEST_ASSERT_EQUAL_INT(-1, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(sent + 1 + JACDAC_EXTRA_TRIES, line.sent.size());
    sent = line.sent.size();
    line.script = {STRETCHED, STRETCHED, HEARD};
    TEST_ASSERT_EQUAL_INT(0x12, got(bus, light, 1, 0x102));
    TEST_ASSERT_EQUAL_UINT(sent + 3, line.sent.size());
    // The same for a write.
    TEST_ASSERT_TRUE(light.mute);
    uint8_t value = 1;
    sent = line.sent.size();
    line.script = {LOST, HEARD};
    TEST_ASSERT_FALSE(bus.set(light, 1, 0x01, &value, 1));
    TEST_ASSERT_EQUAL_UINT(sent + 1, line.sent.size());
    sent = line.sent.size();
    line.script = {STRETCHED, STRETCHED, HEARD};
    TEST_ASSERT_TRUE(bus.set(light, 1, 0x01, &value, 1));
    TEST_ASSERT_EQUAL_UINT(sent + 3, line.sent.size());
}

// Nothing tells whether a command arrived: it is sent once, whatever its start gap.
static void test_a_command_is_never_sent_again() {
    StretchingLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("943aa9036cc36b98", {LED});
    const JacdacDevice& ring = plugged(bus, line, fake);
    line.script = {STRETCHED, HEARD};
    bus.command(ring, 1, 0x0081);
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(0, fake.commands.size());
    TEST_ASSERT_EQUAL_UINT(1, line.script.size());
}

// -- replies kept for 50 ms: a sketch that reads in a tight loop asks 20 times a second at most

static void test_get_reuses_a_reply_younger_than_50_ms() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x00, 0x80});
    const JacdacDevice& light = plugged(bus, line, fake);
    uint8_t out[8];
    uint8_t len = sizeof(out);
    TEST_ASSERT_TRUE(bus.get(light, 1, 0x101, out, len));
    fake.reg(0x101, {0x00, 0x40});
    delay(49);
    len = sizeof(out);
    TEST_ASSERT_TRUE(bus.get(light, 1, 0x101, out, len));
    TEST_ASSERT_EQUAL_UINT8(2, len);
    TEST_ASSERT_EQUAL_HEX8(0x00, out[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80, out[1]);
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
}

static void test_get_asks_again_after_50_ms() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x00, 0x80});
    const JacdacDevice& light = plugged(bus, line, fake);
    uint8_t out[8];
    uint8_t len = sizeof(out);
    TEST_ASSERT_TRUE(bus.get(light, 1, 0x101, out, len));
    fake.reg(0x101, {0x00, 0x40});
    delay(JACDAC_KEEP_MS);
    len = sizeof(out);
    TEST_ASSERT_TRUE(bus.get(light, 1, 0x101, out, len));
    TEST_ASSERT_EQUAL_HEX8(0x40, out[1]);
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
    len = sizeof(out);
    TEST_ASSERT_TRUE(bus.get(light, 1, 0x101, out, len));  // the new reply is the one kept
    TEST_ASSERT_EQUAL_HEX8(0x40, out[1]);
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
    TEST_ASSERT_EQUAL_UINT32(50, JACDAC_KEEP_MS);
}

// One byte of `reg`, read with a get: the first byte of the reply, or -1 without a reply.
static void test_get_keeps_registers_apart() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x11}).reg(0x102, {0x22});
    const JacdacDevice& light = plugged(bus, line, fake);
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_INT(0x22, got(bus, light, 1, 0x102));
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));  // both are kept
    TEST_ASSERT_EQUAL_INT(0x22, got(bus, light, 1, 0x102));
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
}

static void test_get_keeps_services_and_devices_apart() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice two("e031165675cb77ef", {LIGHT_LEVEL, LIGHT_LEVEL});
    two.reg(0x101, {0x11}, 1).reg(0x101, {0x22}, 2);
    FakeJacdacDevice other("943aa9036cc36b98", {LIGHT_LEVEL});
    other.reg(0x101, {0x33});
    line.plug(two);
    line.plug(other);
    bus.poll();
    const JacdacDevice& a = *bus.find(two.id.data());
    const JacdacDevice& b = *bus.find(other.id.data());
    for (int turn = 0; turn < 2; turn++) {
        TEST_ASSERT_EQUAL_INT(0x11, got(bus, a, 1, 0x101));
        TEST_ASSERT_EQUAL_INT(0x22, got(bus, a, 2, 0x101));
        TEST_ASSERT_EQUAL_INT(0x33, got(bus, b, 1, 0x101));
        TEST_ASSERT_EQUAL_UINT(3, line.sent.size());  // the second turn sends nothing
    }
}

// A module that restarted lost its settings: nothing read before the restart is served.
static void test_restart_forgets_the_kept_replies() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x11});
    fake.restarts = 5;
    const JacdacDevice& light = plugged(bus, line, fake);
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));
    fake.reg(0x101, {0x22});
    fake.restarts = 1;
    line.announceAll();
    bus.poll();
    TEST_ASSERT_EQUAL_INT(0x22, got(bus, light, 1, 0x101));  // in the same millisecond
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
}

// The whole reply is kept, whatever the caller had room for.
static void test_a_kept_reply_respects_the_capacity_of_the_caller() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x11, 0x22, 0x33, 0x44});
    const JacdacDevice& light = plugged(bus, line, fake);
    uint8_t small[3] = {0, 0, 0xEE};
    uint8_t len = 2;
    TEST_ASSERT_TRUE(bus.get(light, 1, 0x101, small, len));
    TEST_ASSERT_EQUAL_UINT8(2, len);
    uint8_t out[8] = {};
    len = sizeof(out);
    TEST_ASSERT_TRUE(bus.get(light, 1, 0x101, out, len));
    TEST_ASSERT_EQUAL_UINT8(4, len);
    TEST_ASSERT_EQUAL_HEX8(0x44, out[3]);
    len = 2;
    small[0] = 0;
    TEST_ASSERT_TRUE(bus.get(light, 1, 0x101, small, len));
    TEST_ASSERT_EQUAL_UINT8(2, len);
    TEST_ASSERT_EQUAL_HEX8(0x11, small[0]);
    TEST_ASSERT_EQUAL_HEX8(0xEE, small[2]);  // nothing written past the capacity
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
}

// No driver reads more than JACDAC_KEPT_SIZE bytes today. One that would is asked at each get.
static void test_a_reply_longer_than_the_slot_is_not_kept() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, Bytes(JACDAC_KEPT_SIZE, 0x11)).reg(0x102, Bytes(JACDAC_KEPT_SIZE + 1, 0x22));
    fake.reg(0x103, {0x33});
    const JacdacDevice& light = plugged(bus, line, fake);
    uint8_t out[32] = {};
    for (int turn = 0; turn < 2; turn++) {
        uint8_t len = sizeof(out);
        TEST_ASSERT_TRUE(bus.get(light, 1, 0x101, out, len));
        TEST_ASSERT_EQUAL_UINT8(JACDAC_KEPT_SIZE, len);
        len = sizeof(out);
        TEST_ASSERT_TRUE(bus.get(light, 1, 0x102, out, len));
        TEST_ASSERT_EQUAL_UINT8(JACDAC_KEPT_SIZE + 1, len);
        TEST_ASSERT_EQUAL_HEX8(0x22, out[JACDAC_KEPT_SIZE]);
        TEST_ASSERT_EQUAL_INT(0x33, got(bus, light, 1, 0x103));  // its neighbour is intact
    }
    TEST_ASSERT_EQUAL_UINT(4, line.sent.size());  // 0x101 and 0x103 once, 0x102 twice
}

static void test_set_forgets_the_kept_reply() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("943aa9036cc36b98", {LED});
    fake.reg(0x01, {0x10}).reg(0x02, {0x77});
    const JacdacDevice& ring = plugged(bus, line, fake);
    TEST_ASSERT_EQUAL_INT(0x10, got(bus, ring, 1, 0x01));
    TEST_ASSERT_EQUAL_INT(0x77, got(bus, ring, 1, 0x02));
    uint8_t value = 0x1A;
    TEST_ASSERT_TRUE(bus.set(ring, 1, 0x01, &value, 1));
    TEST_ASSERT_EQUAL_UINT(3, line.sent.size());
    TEST_ASSERT_EQUAL_INT(0x1A, got(bus, ring, 1, 0x01));  // asked again, in the same millisecond
    TEST_ASSERT_EQUAL_UINT(4, line.sent.size());
    TEST_ASSERT_EQUAL_INT(0x77, got(bus, ring, 1, 0x02));  // the other register is still kept
    TEST_ASSERT_EQUAL_UINT(4, line.sent.size());
}

// The module may have taken the value and its acknowledgement be lost. The module is mute
// first, so that the set gives up after 30 ms: after three tries the reply would be too old
// anyway.
static void test_a_set_without_ack_forgets_the_kept_reply() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("943aa9036cc36b98", {LED});
    fake.reg(0x01, {0x10});
    const JacdacDevice& ring = plugged(bus, line, fake);
    TEST_ASSERT_EQUAL_INT(-1, got(bus, ring, 1, 0x1FF));  // a register it lacks: mute from now
    TEST_ASSERT_TRUE(ring.mute);
    TEST_ASSERT_EQUAL_INT(0x10, got(bus, ring, 1, 0x01));
    fake.acks = false;
    const uint32_t t0 = millis();
    uint8_t value = 0x1A;
    TEST_ASSERT_FALSE(bus.set(ring, 1, 0x01, &value, 1));
    TEST_ASSERT_EQUAL_UINT32(JACDAC_TIMEOUT_MS, millis() - t0);
    const size_t sent = line.sent.size();
    TEST_ASSERT_EQUAL_INT(0x1A, got(bus, ring, 1, 0x01));
    TEST_ASSERT_EQUAL_UINT(sent + 1, line.sent.size());
}

// Slots are filled in order. The first one is freed by a set and read again, so that it holds the
// newest reply and the oldest one, of 0x101, is in the second slot.
static void test_a_full_table_drops_the_oldest_reply() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    for (uint16_t r = 0; r <= JACDAC_MAX_KEPT; r++) {
        fake.reg(0x100 + r, {static_cast<uint8_t>(r)});
    }
    const JacdacDevice& light = plugged(bus, line, fake);
    const uint32_t t0 = millis();
    for (uint16_t r = 0; r < JACDAC_MAX_KEPT; r++) {
        TEST_ASSERT_EQUAL_INT(r, got(bus, light, 1, 0x100 + r));
        delay(1);
    }
    const uint8_t zero = 0;
    TEST_ASSERT_TRUE(bus.set(light, 1, 0x100, &zero, 1));
    TEST_ASSERT_EQUAL_INT(0, got(bus, light, 1, 0x100));
    delay(1);
    TEST_ASSERT_EQUAL_INT(JACDAC_MAX_KEPT, got(bus, light, 1, 0x100 + JACDAC_MAX_KEPT));
    const size_t sent = line.sent.size();
    for (uint16_t r = 0; r <= JACDAC_MAX_KEPT; r++) {
        if (r != 1) {
            TEST_ASSERT_EQUAL_INT(r, got(bus, light, 1, 0x100 + r));  // the others are kept
        }
    }
    TEST_ASSERT_EQUAL_UINT(sent, line.sent.size());
    TEST_ASSERT_EQUAL_INT(1, got(bus, light, 1, 0x101));  // the oldest one gave its slot
    TEST_ASSERT_EQUAL_UINT(sent + 1, line.sent.size());
    TEST_ASSERT_TRUE(millis() - t0 < JACDAC_KEEP_MS);  // nothing got too old meanwhile
}

// A device seen after attach() has a generation no kept reply holds: only a reference taken
// before can show that the table was emptied.
static void test_attach_forgets_the_kept_replies() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x11});
    const JacdacDevice& light = plugged(bus, line, fake);
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));
    bus.attach(line);
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
}

// Generation 0 marks a free slot of the kept replies: no device ever gets it.
static void test_generations_skip_zero_at_the_wrap() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x11});
    fake.restarts = 5;
    const JacdacDevice& light = plugged(bus, line, fake);
    bool wrapped = false;
    for (uint32_t k = 0; k < 0x10000u && !wrapped; k++) {
        const uint16_t before = light.generation;
        fake.restarts = 1;  // a restart
        line.announceAll();
        fake.restarts = 5;
        line.announceAll();
        bus.poll();
        TEST_ASSERT_NOT_EQUAL(0, light.generation);
        TEST_ASSERT_NOT_EQUAL(before, light.generation);
        wrapped = light.generation < before;
    }
    TEST_ASSERT_TRUE(wrapped);
    TEST_ASSERT_EQUAL_UINT16(1, light.generation);
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
}

// After the wrap of the counter, a module that restarted can get the generation of another one
// still plugged: their replies must not be shared.
static void test_kept_replies_stay_apart_when_generations_collide() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice stable("e031165675cb77ef", {LIGHT_LEVEL});
    FakeJacdacDevice other("943aa9036cc36b98", {LIGHT_LEVEL});
    stable.reg(0x101, {0x11});
    other.reg(0x101, {0x33});
    const JacdacDevice& a = plugged(bus, line, stable);
    other.restarts = 5;
    line.plug(other);
    bus.poll();
    const JacdacDevice& b = *bus.find(other.id.data());
    for (uint32_t k = 0; k < 0x10000u && b.generation != a.generation; k++) {
        other.restarts = 1;  // a restart
        line.announceAll();
        other.restarts = 5;
        line.announceAll();
        bus.poll();
    }
    TEST_ASSERT_EQUAL_UINT16(a.generation, b.generation);
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, a, 1, 0x101));
    TEST_ASSERT_EQUAL_INT(0x33, got(bus, b, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
}

// The age of a reply wraps with millis(): once found too old, it must not look young again one
// turn of the clock later, even when the get that found it got no answer.
static void test_a_stale_reply_is_dropped_when_seen() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x11});
    const JacdacDevice& light = plugged(bus, line, fake);
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));
    const uint32_t at = millis();
    delay(JACDAC_KEEP_MS);
    fake.silent = true;
    TEST_ASSERT_EQUAL_INT(-1, got(bus, light, 1, 0x101));
    fake.silent = false;
    fake.reg(0x101, {0x22});
    millisClock() = at + 1;  // 2^32 ms later, the reply would be 1 ms old
    line.announceAll();
    bus.poll();
    const size_t sent = line.sent.size();
    TEST_ASSERT_EQUAL_INT(0x22, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(sent + 1, line.sent.size());
}

static void test_get_without_reply_is_not_kept() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x11});
    const JacdacDevice& light = plugged(bus, line, fake);
    fake.silent = true;
    TEST_ASSERT_EQUAL_INT(-1, got(bus, light, 1, 0x101));
    fake.silent = false;
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(4, line.sent.size());
    // Nor does a get without reply fall back on a reply that is too old.
    delay(JACDAC_KEEP_MS);
    fake.silent = true;
    TEST_ASSERT_EQUAL_INT(-1, got(bus, light, 1, 0x101));
}

// Only a restart empties the table: a module announces twice a second.
static void test_a_kept_reply_survives_a_plain_announce() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x11});
    const JacdacDevice& light = plugged(bus, line, fake);
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));
    fake.reg(0x101, {0x22});
    line.announceAll();
    bus.poll();
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
}

// A get without reply makes the module mute, not its kept replies. The second get of the
// missing register gives up after 30 ms, which leaves the kept one young enough.
static void test_a_kept_reply_is_served_while_the_device_is_mute() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x11});
    const JacdacDevice& light = plugged(bus, line, fake);
    TEST_ASSERT_EQUAL_INT(-1, got(bus, light, 1, 0x1FF));
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_INT(-1, got(bus, light, 1, 0x1FF));
    TEST_ASSERT_TRUE(light.mute);
    TEST_ASSERT_EQUAL_UINT(5, line.sent.size());
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(5, line.sent.size());
}

static void test_kept_replies_survive_the_wrap_of_millis() {
    millisClock() = 0xFFFFFFE0u;  // before the module is seen, or it would be forgotten
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x11});
    const JacdacDevice& light = plugged(bus, line, fake);
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));
    fake.reg(0x101, {0x22});
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));  // before the wrap
    delay(JACDAC_KEEP_MS - 1);
    TEST_ASSERT_TRUE(millis() < JACDAC_KEEP_MS);  // past the wrap
    TEST_ASSERT_EQUAL_INT(0x11, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    delay(1);
    TEST_ASSERT_EQUAL_INT(0x22, got(bus, light, 1, 0x101));
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
}

static void test_get_from_the_cache_sends_nothing_and_takes_no_time() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x00, 0x80});
    const JacdacDevice& light = plugged(bus, line, fake);
    uint8_t out[8];
    uint8_t len = sizeof(out);
    TEST_ASSERT_TRUE(bus.get(light, 1, 0x101, out, len));
    const size_t sent = line.sent.size();
    const int reads = line.reads;
    const uint32_t ms = millis();
    const uint32_t us = micros();
    len = sizeof(out);
    TEST_ASSERT_TRUE(bus.get(light, 1, 0x101, out, len));
    TEST_ASSERT_EQUAL_UINT(sent, line.sent.size());
    TEST_ASSERT_EQUAL_INT(reads, line.reads);  // not even a look at the line
    TEST_ASSERT_EQUAL_UINT32(ms, millis());
    TEST_ASSERT_EQUAL_UINT32(us, micros());
}

// A module that tells an event before it acknowledges a set.
struct EventBeforeAckDevice : FakeJacdacDevice {
    using FakeJacdacDevice::FakeJacdacDevice;

    std::vector<Bytes> handle(const Bytes& data) override {
        std::vector<Bytes> out = FakeJacdacDevice::handle(data);
        if ((data[15] & 0xF0) == 0x20) {
            out.insert(out.begin(), event(1, 0x01));
        }
        return out;
    }
};

struct ReadInHandler {
    JacdacBus* bus;
    const JacdacDevice* device;
    int value;
};

static void readInHandler(void* ctx, uint8_t, const uint8_t*, uint8_t) {
    ReadInHandler* read = static_cast<ReadInHandler*>(ctx);
    read->value = got(*read->bus, *read->device, 1, 0x01);
}

// What a handler reads while the set waits for its acknowledgement is not served after it.
static void test_a_reply_read_by_a_handler_during_a_set_is_forgotten() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    EventBeforeAckDevice fake("943aa9036cc36b98", {LED});
    fake.reg(0x01, {0x10});
    const JacdacDevice& ring = plugged(bus, line, fake);
    ReadInHandler read = {&bus, &ring, -1};
    TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, readInHandler, &read));
    const uint8_t value = 0x1A;
    TEST_ASSERT_TRUE(bus.set(ring, 1, 0x01, &value, 1));
    TEST_ASSERT_EQUAL_INT(0x1A, read.value);  // the handler ran, and its get was answered
    fake.reg(0x01, {0x2B});
    const size_t sent = line.sent.size();
    TEST_ASSERT_EQUAL_INT(0x2B, got(bus, ring, 1, 0x01));
    TEST_ASSERT_EQUAL_UINT(sent + 1, line.sent.size());
}

static void test_set_waits_for_ack_and_retries() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("943aa9036cc36b98", {LED});
    fake.ackAfter = 1;
    const JacdacDevice& ring = plugged(bus, line, fake);
    uint8_t value = 0x1A;
    TEST_ASSERT_TRUE(bus.set(ring, 1, 0x01, &value, 1));
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
    TEST_ASSERT_EQUAL_UINT8(1, std::get<0>(fake.writes[0]));
    TEST_ASSERT_EQUAL_HEX16(0x01, std::get<1>(fake.writes[0]));
    TEST_ASSERT_EQUAL_HEX8(0x1A, std::get<2>(fake.writes[0])[0]);
}

static void test_set_gives_up_after_three_frames() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("943aa9036cc36b98", {LED});
    fake.acks = false;
    const JacdacDevice& ring = plugged(bus, line, fake);
    uint8_t value = 0x1A;
    TEST_ASSERT_FALSE(bus.set(ring, 1, 0x01, &value, 1));
    TEST_ASSERT_EQUAL_UINT(3, line.sent.size());
}

static void test_command_is_sent_without_ack() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("943aa9036cc36b98", {LED});
    const JacdacDevice& ring = plugged(bus, line, fake);
    bus.command(ring, 0, 0x81);
    TEST_ASSERT_EQUAL_UINT(1, fake.commands.size());
    TEST_ASSERT_EQUAL_UINT8(0, std::get<0>(fake.commands[0]));
    TEST_ASSERT_EQUAL_HEX16(0x81, std::get<1>(fake.commands[0]));
    TEST_ASSERT_EQUAL_UINT(0, std::get<2>(fake.commands[0]).size());
    TEST_ASSERT_EQUAL_HEX8(JACDAC_CMD_FLAG, line.sent[0][3]);
}

static void test_event_counted_once() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    plugged(bus, line, fake);
    Seen seen;
    TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &seen));
    line.emit(fake, 1, 0x01);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, seen.codes.size());
    TEST_ASSERT_EQUAL_UINT8(0x01, seen.codes[0]);
    TEST_ASSERT_EQUAL_UINT(0, seen.payloads[0].size());
    line.emit(fake, 1, 0x02, {0x10, 0x00});
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(2, seen.codes.size());
    TEST_ASSERT_EQUAL_UINT8(0x02, seen.codes[1]);
    TEST_ASSERT_EQUAL_UINT(2, seen.payloads[1].size());
    TEST_ASSERT_EQUAL_HEX8(0x10, seen.payloads[1][0]);
}

static void test_events_of_unsubscribed_devices_are_dropped() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    plugged(bus, line, fake);
    Seen seen;
    bus.subscribe(fake.id.data(), 1, record, &seen);
    bus.unsubscribe(fake.id.data(), 1, &seen);
    line.emit(fake, 1, 0x01);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(0, seen.codes.size());
}

// Two objects of the same module: each one hears the event, once.
static void test_two_listeners_both_hear_an_event() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    plugged(bus, line, fake);
    Seen first;
    Seen second;
    TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &first));
    TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &second));
    TEST_ASSERT_EQUAL_UINT(1, bus.subscriptionCount());  // one service heard, by two
    const Bytes event = fake.event(1, 0x01);
    line.inject(event);
    line.inject(event);  // the copy the module sends
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, first.codes.size());
    TEST_ASSERT_EQUAL_UINT(1, second.codes.size());
    delay(450);  // past the copies: only the event counter tells it is a repeat
    line.inject(event);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, first.codes.size());
    TEST_ASSERT_EQUAL_UINT(1, second.codes.size());
    line.inject(fake.event(1, 0x02));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(2, first.codes.size());
    TEST_ASSERT_EQUAL_UINT(2, second.codes.size());
}

// An object destroyed takes its own listener away, not the one of the others.
static void test_unsubscribing_one_listener_leaves_the_other() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    plugged(bus, line, fake);
    Seen first;
    Seen second;
    bus.subscribe(fake.id.data(), 1, record, &first);
    bus.subscribe(fake.id.data(), 1, record, &second);
    const Bytes event = fake.event(1, 0x01);
    line.inject(event);
    bus.poll();
    bus.unsubscribe(fake.id.data(), 1, &second);
    TEST_ASSERT_EQUAL_UINT(1, bus.subscriptionCount());
    delay(450);
    line.inject(event);  // a late repeat: the event counter stayed with the listener left
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, first.codes.size());
    line.inject(fake.event(1, 0x02));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(2, first.codes.size());
    TEST_ASSERT_EQUAL_UINT(1, second.codes.size());
    bus.unsubscribe(fake.id.data(), 1, &second);  // gone already: nothing changes
    TEST_ASSERT_EQUAL_UINT(1, bus.subscriptionCount());
    bus.unsubscribe(fake.id.data(), 1, &first);
    TEST_ASSERT_EQUAL_UINT(0, bus.subscriptionCount());
    uint8_t value = 0;
    TEST_ASSERT_FALSE(bus.counter(fake.id.data(), 1, value));
}

// An object configured again after a restart of its module subscribes again.
static void test_the_same_listener_twice_hears_once() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    plugged(bus, line, fake);
    Seen seen;
    TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &seen));
    TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &seen));
    line.inject(fake.event(1, 0x01));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, seen.codes.size());
    bus.unsubscribe(fake.id.data(), 1, &seen);
    TEST_ASSERT_EQUAL_UINT(0, bus.subscriptionCount());
}

static void test_a_service_is_heard_by_a_bounded_number_of_listeners() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    plugged(bus, line, fake);
    Seen seen[JACDAC_MAX_LISTENERS + 1];
    for (size_t k = 0; k < JACDAC_MAX_LISTENERS; k++) {
        TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &seen[k]));
    }
    Seen& late = seen[JACDAC_MAX_LISTENERS];
    TEST_ASSERT_FALSE(bus.subscribe(fake.id.data(), 1, record, &late));
    line.inject(fake.event(1, 0x01));
    bus.poll();
    for (size_t k = 0; k < JACDAC_MAX_LISTENERS; k++) {
        TEST_ASSERT_EQUAL_UINT(1, seen[k].codes.size());
    }
    TEST_ASSERT_EQUAL_UINT(0, late.codes.size());
    bus.unsubscribe(fake.id.data(), 1, &seen[1]);  // a place given back is taken again
    TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &late));
    line.inject(fake.event(1, 0x02));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, late.codes.size());
    TEST_ASSERT_EQUAL_UINT(1, seen[1].codes.size());
    TEST_ASSERT_EQUAL_UINT(2, seen[0].codes.size());
}

static void test_poll_with_nothing_received_reads_once() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    line.reads = 0;
    bus.poll();
    TEST_ASSERT_EQUAL_INT(1, line.reads);
}

static void test_same_announce_keeps_the_device() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    line.inject(jacdacHex(JACDAC_BENCH_LIGHT));
    bus.poll();
    uint16_t generation = bus.device(0).generation;
    line.inject(jacdacHex(JACDAC_BENCH_LIGHT));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
    TEST_ASSERT_EQUAL_UINT16(generation, bus.device(0).generation);
}

static void test_restart_gives_a_new_device() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.restarts = 5;
    line.plug(fake);
    bus.poll();
    uint16_t before = bus.device(0).generation;
    fake.restarts = 1;
    line.announceAll();
    fake.restarts = 5;
    line.announceAll();
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
    TEST_ASSERT_NOT_EQUAL(before, bus.device(0).generation);
}

static void test_late_repeat_of_an_older_event_is_dropped() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    plugged(bus, line, fake);
    Seen seen;
    bus.subscribe(fake.id.data(), 1, record, &seen);
    Bytes down = fake.event(1, 0x01);
    Bytes up = fake.event(1, 0x02, {0x10, 0, 0, 0});
    for (const Bytes* data : {&down, &up, &down, &up}) {
        line.inject(*data);
    }
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(2, seen.codes.size());
    TEST_ASSERT_EQUAL_UINT8(0x01, seen.codes[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, seen.codes[1]);
}

static void test_event_counter_wraps() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    plugged(bus, line, fake);
    Seen seen;
    bus.subscribe(fake.id.data(), 1, record, &seen);
    fake.counter = 0x7E;
    for (int k = 0; k < 4; k++) {  // counters 0x7F, 0, 1, 2
        line.inject(fake.event(1, 0x01));
    }
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(4, seen.codes.size());
}

// The counter climbs at every announce, up to 15: below, the same one twice is a second restart.
static void test_a_restart_is_a_counter_that_does_not_climb() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    fake.restarts = 13;
    plugged(bus, line, fake);
    uint16_t generation = bus.device(0).generation;
    const uint8_t counters[] = {14, 15, 15, 1, 1, 2};
    const bool restarted[] = {false, false, false, true, true, false};
    for (size_t k = 0; k < sizeof(counters); k++) {
        fake.restarts = counters[k];
        line.inject(fake.announce());
        bus.poll();
        TEST_ASSERT_EQUAL(restarted[k], generation != bus.device(0).generation);
        generation = bus.device(0).generation;
    }
}

static void test_restart_forgets_the_event_counters() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    fake.restarts = 5;
    plugged(bus, line, fake);
    Seen seen;
    bus.subscribe(fake.id.data(), 1, record, &seen);
    for (int k = 0; k < 3; k++) {
        line.inject(fake.event(1, 0x01));
    }
    bus.poll();
    fake.restarts = 1;
    fake.counter = 0;
    line.announceAll();
    line.inject(fake.event(1, 0x01));  // counter 1, older than 3 before the restart
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(4, seen.codes.size());
}

// The copies of an event span 120 ms: the announce of a restart may come between them.
static void test_late_copy_after_a_restart_announce_is_dropped() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    fake.restarts = 5;
    plugged(bus, line, fake);
    Seen seen;
    bus.subscribe(fake.id.data(), 1, record, &seen);
    fake.restarts = 1;
    const Bytes event = fake.event(1, 0x01);  // woken before its announce
    line.inject(event);
    bus.poll();
    delay(100);
    line.announceAll();
    line.inject(event);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, seen.codes.size());
}

// The time is counted when the bus is read, not when the module sends: a sketch that looks
// every 100 ms reads the copy sent at 120 ms 200 ms after the first one.
static void test_the_last_copy_read_late_after_a_restart_is_no_new_event() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    fake.restarts = 5;
    plugged(bus, line, fake);
    Seen seen;
    bus.subscribe(fake.id.data(), 1, record, &seen);
    fake.restarts = 1;
    fake.counter = 0;
    const Bytes event = fake.event(1, 0x01);  // woken before its announce
    line.inject(event);
    bus.poll();
    line.announceAll();
    delay(20);
    line.inject(event);  // the copy sent at 20 ms
    delay(80);           // the sketch is held: a screen refresh, a long call
    bus.poll();
    delay(20);
    line.inject(event);  // the copy sent at 120 ms
    delay(80);
    bus.poll();  // read 200 ms after the first one
    TEST_ASSERT_EQUAL_UINT(1, seen.codes.size());
    line.inject(fake.event(1, 0x02));  // another counter: heard at once
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(2, seen.codes.size());
}

// The price: a new press with the counter and the code of the last one is lost in that window.
static void test_copies_are_dropped_for_400_ms_after_the_event_heard() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    fake.restarts = 5;
    plugged(bus, line, fake);
    Seen seen;
    bus.subscribe(fake.id.data(), 1, record, &seen);
    const Bytes event = fake.event(1, 0x01);
    line.inject(event);
    bus.poll();
    delay(10);
    fake.restarts = 1;
    line.announceAll();
    bus.poll();
    delay(389);  // 399 ms after the event
    line.inject(event);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, seen.codes.size());
    delay(1);  // 400 ms after the event: no copy is read that late, a new press
    line.inject(event);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(2, seen.codes.size());
}

// Counted from 1 again, the event looked older than the last one heard (issue #764).
static void test_event_between_a_restart_and_its_announce_counts() {
    for (const uint8_t before : {1, 2, 5, 64, 65, 127}) {
        FakeJacdacLine line;
        JacdacBus bus;
        bus.attach(line);
        FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
        fake.restarts = 5;
        plugged(bus, line, fake);
        Seen seen;
        bus.subscribe(fake.id.data(), 1, record, &seen);
        fake.counter = static_cast<uint8_t>(before - 1);
        line.inject(fake.event(1, 0x01));
        bus.poll();
        TEST_ASSERT_EQUAL_UINT(1, seen.codes.size());
        delay(250);
        bus.poll();
        fake.restarts = 1;
        fake.counter = 0;
        const Bytes event = fake.event(1, 0x01);
        for (const uint32_t wait : {0, 20, 100}) {  // its three copies
            delay(wait);
            line.inject(event);
            bus.poll();
        }
        TEST_ASSERT_EQUAL_UINT(2, seen.codes.size());
        line.announceAll();
        line.inject(fake.event(1, 0x02));
        bus.poll();
        TEST_ASSERT_EQUAL_UINT(3, seen.codes.size());
    }
}

// Two events 60 ms apart, then a long call: the last copies, the older event first, wait in the
// port. The time they are read tells nothing, the read before them does.
static void test_copies_read_late_by_a_held_sketch_are_dropped() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    plugged(bus, line, fake);
    Seen seen;
    bus.subscribe(fake.id.data(), 1, record, &seen);
    const Bytes down = fake.event(1, 0x01);
    line.inject(down);
    bus.poll();
    delay(60);
    const Bytes up = fake.event(1, 0x02);
    line.inject(up);
    bus.poll();
    line.inject(down);
    line.inject(up);
    delay(5000);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(2, seen.codes.size());
}

// choose() gives the counter to the object chosen, which has heard no event yet.
static void test_event_after_a_restart_counts_with_a_counter_given() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    fake.restarts = 5;
    plugged(bus, line, fake);
    Seen seen;
    bus.subscribe(fake.id.data(), 1, record, &seen);
    bus.setCounter(fake.id.data(), 1, 4);
    delay(250);
    bus.poll();
    line.inject(fake.event(1, 0x01));  // counter 1, its announce is to come
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, seen.codes.size());
}

static void test_same_counter_and_code_long_after_a_restart_counts() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    fake.restarts = 5;
    plugged(bus, line, fake);
    Seen seen;
    bus.subscribe(fake.id.data(), 1, record, &seen);
    line.inject(fake.event(1, 0x01));
    bus.poll();
    delay(450);
    fake.restarts = 1;
    fake.counter = 0;
    line.announceAll();
    line.inject(fake.event(1, 0x01));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(2, seen.codes.size());
}

// A get or a set keeps the interrupt out from its first line to its last.
static void test_get_and_set_hold_the_bus() {
    FakeJacdacLine line;
    Jacdac.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(Jacdac, line, ring);
    int fromIsr = 0;
    const std::function<void()> tick = clockHook();
    clockHook() = [&] {
        tick();
        const int before = line.reads;
        Jacdac.pollFromIsr();
        fromIsr += line.reads - before;
    };
    ring.silent = true;  // no answer: the bus waits, delay(1) between two polls
    uint8_t out[4];
    uint8_t len = sizeof(out);
    const bool got = Jacdac.get(d, 1, 0x101, out, len);
    const uint8_t value = 1;
    const bool set = Jacdac.set(d, 1, 0x001, &value, 1);
    clockHook() = tick;
    TEST_ASSERT_FALSE(got);
    TEST_ASSERT_FALSE(set);
    TEST_ASSERT_EQUAL_INT(0, fromIsr);
}

static void test_poll_from_isr_waits_while_busy() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    line.inject(jacdacHex(JACDAC_BENCH_LIGHT));
    {
        JacdacBus::Guard guard(bus);
        bus.pollFromIsr();
        TEST_ASSERT_EQUAL_UINT(0, bus.deviceCount());
    }
    bus.pollFromIsr();
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
}

// -- client announce: modules that hear none for 2 s act as if no brain were connected

static void test_start_announces_the_board_as_a_client() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    bus.start();
    const std::vector<Bytes> announces = line.clientAnnounces();
    TEST_ASSERT_EQUAL_UINT(2, announces.size());  // at once, then 500 ms later
    const Bytes board = {0xB0, 0xB1, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7};
    const Bytes first = fakeJacdacFrame(board, 0x00, 0, 0x0000, {1, 0x0F, 1, 0});
    const Bytes second = fakeJacdacFrame(board, 0x00, 0, 0x0000, {2, 0x0F, 1, 0});
    TEST_ASSERT_TRUE(first == announces[0]);
    TEST_ASSERT_TRUE(second == announces[1]);
}

static void test_keep_announcing_sends_only_what_is_due() {
    JacdacBus unplugged;
    unplugged.keepAnnouncing();  // no port: nothing to do
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    bus.start();
    line.sent.clear();
    bus.keepAnnouncing();  // start() has just announced
    TEST_ASSERT_EQUAL_UINT(0, line.clientAnnounces().size());
    delay(500);
    bus.keepAnnouncing();
    bus.keepAnnouncing();
    TEST_ASSERT_EQUAL_UINT(1, line.clientAnnounces().size());
    delay(400);
    bus.keepAnnouncing();
    TEST_ASSERT_EQUAL_UINT(1, line.clientAnnounces().size());
    delay(100);
    bus.keepAnnouncing();
    TEST_ASSERT_EQUAL_UINT(2, line.clientAnnounces().size());
}

static void test_client_announce_goes_on_while_the_sketch_waits() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    bus.start();
    line.sent.clear();
    for (int ms = 0; ms < 10000; ms++) {  // the sketch is in delay(): only the interrupt runs
        delay(1);
        if (bus.announceDue()) {
            bus.announceFromIsr();
        }
    }
    const std::vector<Bytes> announces = line.clientAnnounces();
    TEST_ASSERT_EQUAL_UINT(20, announces.size());
    TEST_ASSERT_EQUAL_INT(20, line.sentFromIsr);
    TEST_ASSERT_EQUAL_UINT8(15, announces.back()[16]);  // the restart counter stays at 15
}

static void test_client_announce_waits_for_a_public_method_and_a_frame() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    bus.start();
    line.sent.clear();
    delay(600);
    TEST_ASSERT_TRUE(bus.announceDue());
    {
        JacdacBus::Guard guard(bus);
        bus.announceFromIsr();
        TEST_ASSERT_EQUAL_UINT(0, line.sent.size());
    }
    line.receivingFor = 1;
    bus.announceFromIsr();
    TEST_ASSERT_EQUAL_UINT(0, line.sent.size());
    TEST_ASSERT_TRUE(bus.announceDue());  // still due: the next tick will do
    bus.announceFromIsr();
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    TEST_ASSERT_FALSE(bus.announceDue());
    bus.announceFromIsr();
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
}

// The announce sent from the interrupt stays 1 ms after a frame of the sketch.
static void test_client_announce_from_the_interrupt_keeps_1_ms_after_a_frame_of_the_board() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(bus, line, ring);
    bus.start();
    delay(600);
    bus.announceFromIsr();  // from here on, the next one is due in 500 ms
    delay(499);
    line.sent.clear();
    line.sentAt.clear();
    line.endedAt.clear();
    bus.command(d, 0, 0x81);  // not due yet: the command goes alone
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    millisClock() += 1;  // the tick that makes the announce due, 400 us after the command
    delayMicroseconds(400);
    TEST_ASSERT_TRUE(bus.announceDue());
    bus.announceFromIsr();
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    TEST_ASSERT_TRUE(bus.announceDue());  // still due: the next tick will do
    delayMicroseconds(JACDAC_APART_US - 400);
    bus.announceFromIsr();
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
    TEST_ASSERT_EQUAL_UINT32(JACDAC_APART_US, line.sentAt[1] - line.endedAt[0]);
}

// After a frame of a module it goes out at once, as a frame of the sketch does.
static void test_client_announce_from_the_interrupt_goes_out_after_a_frame_of_a_module() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    bus.start();
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    delay(600);
    line.sent.clear();
    TEST_ASSERT_TRUE(bus.announceDue());
    line.inject(ring.announce());
    bus.announceFromIsr();
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    bus.poll();  // the frame of the module is read by who reads the line
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
}

static void test_a_frame_stays_1_ms_after_the_announce_from_the_interrupt() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice ring("943aa9036cc36b98", {LED});
    const JacdacDevice& d = plugged(bus, line, ring);
    bus.start();
    delay(600);
    line.sent.clear();
    line.sentAt.clear();
    line.endedAt.clear();
    line.echo = false;  // only what the bus noted at the end of the announce counts
    bus.announceFromIsr();
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    delayMicroseconds(200);
    bus.command(d, 0, 0x81);
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
    TEST_ASSERT_EQUAL_UINT32(JACDAC_APART_US, line.sentAt[1] - line.endedAt[0]);
}

static void test_busy_sketch_announces_before_its_own_frame() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    fake.reg(0x101, {0x34, 0x12});
    line.plug(fake);
    bus.start();
    line.sent.clear();
    delay(600);  // the interrupt never found the bus free
    uint8_t out[4];
    uint8_t len = sizeof(out);
    bus.poll();
    TEST_ASSERT_TRUE(bus.get(bus.device(0), 1, 0x101, out, len));
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(1, line.clientAnnounces().size());
    TEST_ASSERT_EQUAL_HEX8(0x0F, line.sent[0][17]);  // the announce, then the get
    TEST_ASSERT_EQUAL_INT(0, line.sentFromIsr);
    TEST_ASSERT_EQUAL_UINT32(JACDAC_APART_US, line.sentAt[1] - line.endedAt[0]);  // 1 ms apart
}

static void test_no_client_announce_before_the_bus_is_used() {
    FakeJacdacLine line;
    JacdacBus bus;
    TEST_ASSERT_FALSE(bus.announceDue());
    bus.announceFromIsr();
    bus.attach(line);
    delay(5000);
    TEST_ASSERT_FALSE(bus.announceDue());
    bus.announceFromIsr();
    TEST_ASSERT_EQUAL_UINT(0, line.sent.size());
}

// -- replay in the background: what a driver wrote goes back to a module that restarted

constexpr uint32_t SERVO = 0x12FC9103;

/// The sketch sleeps for `ms`: only the system tick runs, and the interrupt it raises.
static void sleepTicking(JacdacBus& bus, uint32_t ms) {
    for (uint32_t k = 0; k < ms; k++) {
        delay(1);
        if (bus.announceDue() || bus.replayDue()) {
            bus.tickFromIsr();
        }
    }
}

/// The module restarts: it forgets what it was told, and its announce counter starts again.
static void restartNow(FakeJacdacLine& line, FakeJacdacDevice& fake) {
    fake.restarts = 5;  // a real restart each time: the counter climbs, then falls
    line.announceAll();
    fake.restarts = 1;
    fake.writes.clear();
    fake.commands.clear();
    line.announceAll();
}

/// The frames of the board that are not its announce, by their place in `line.sent`.
static std::vector<size_t> framesToModules(const FakeJacdacLine& line) {
    std::vector<size_t> out;
    for (size_t i = 0; i < line.sent.size(); i++) {
        if (line.sent[i][3] & 0x01) {
            out.push_back(i);
        }
    }
    return out;
}

using Written = std::tuple<uint8_t, uint16_t, Bytes>;

static const uint8_t BRIGHT[] = {26};
static const uint8_t CAP[] = {60, 0};
static const uint8_t IMAGE[] = {1, 2, 3, 4, 5, 6};
static const JacdacWrite RING_WRITES[] = {
    {BRIGHT, JACDAC_SET | 0x01, 1}, {CAP, JACDAC_SET | 0x07, 2}, {IMAGE, JACDAC_SET | 0x02, 6}};
static const std::vector<Written> RING_WRITTEN = {Written(1, 0x01, {26}), Written(1, 0x07, {60, 0}),
                                                  Written(1, 0x02, {1, 2, 3, 4, 5, 6})};

static FakeJacdacDevice oldRing(const char* id = "943aa9036cc36b98") {
    FakeJacdacDevice d(id, {LED});
    d.restarts = 5;
    return d;
}

static void test_a_restart_is_replayed_in_the_background_in_order() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    sleepTicking(bus, 1200);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());  // plain announces: nothing to write again
    TEST_ASSERT_FALSE(bus.replayDue());
    line.sent.clear();
    line.sentAt.clear();
    line.sentFromIsr = 0;
    restartNow(line, fake);
    sleepTicking(bus, 1200);  // no method of the sketch is called
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
    const std::vector<size_t> frames = framesToModules(line);
    TEST_ASSERT_EQUAL_UINT(3, frames.size());
    for (size_t k = 0; k < frames.size(); k++) {
        TEST_ASSERT_EQUAL_HEX8(0x01, line.sent[frames[k]][3]);  // a command, no acknowledgement
        if (k > 0) {                                            // one frame per tick of the replay
            TEST_ASSERT_GREATER_OR_EQUAL_UINT32(
                JACDAC_REPLAY_STEP_MS * 1000, line.sentAt[frames[k]] - line.sentAt[frames[k - 1]]);
        }
    }
    TEST_ASSERT_EQUAL_INT(static_cast<int>(line.sent.size()), line.sentFromIsr);
    TEST_ASSERT_FALSE(bus.replayDue());
    sleepTicking(bus, 3000);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());  // once
}

// Issue #772: real modules ignore a frame whose start gap was stretched, and nothing
// acknowledges a replay.
static void test_a_replayed_frame_whose_start_gap_was_stretched_goes_once_more() {
    StretchingLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    bus.keepAnnouncing();
    line.sent.clear();
    line.script = {STRETCHED, HEARD, HEARD, STRETCHED, HEARD};
    sleepTicking(bus, 400);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
    TEST_ASSERT_EQUAL_UINT(5, framesToModules(line).size());
    TEST_ASSERT_FALSE(bus.replayDue());
}

static void test_a_replayed_frame_goes_twice_at_most() {
    StretchingLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    bus.keepAnnouncing();
    line.sent.clear();
    line.script = std::deque<Gap>(20, STRETCHED);
    sleepTicking(bus, 450);
    TEST_ASSERT_EQUAL_UINT(6, framesToModules(line).size());
    TEST_ASSERT_FALSE(bus.replayDue());
}

static void test_the_tick_reads_the_line() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    bus.start();
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    TEST_ASSERT_EQUAL_UINT(0, bus.deviceCount());
    sleepTicking(bus, 600);
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
}

static void test_one_frame_per_tick_the_announce_first() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    delay(600);  // both are due
    TEST_ASSERT_TRUE(bus.announceDue());
    TEST_ASSERT_TRUE(bus.replayDue());
    line.sent.clear();
    bus.tickFromIsr();
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(1, line.clientAnnounces().size());
    TEST_ASSERT_TRUE(bus.replayDue());
    delay(1);
    bus.tickFromIsr();
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
    TEST_ASSERT_FALSE(bus.replayDue());  // the next one in 50 ms
    bus.tickFromIsr();
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
}

static void test_replay_waits_for_a_public_method_and_a_frame() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    delay(100);
    TEST_ASSERT_TRUE(bus.replayDue());
    {
        JacdacBus::Guard guard(bus);
        bus.tickFromIsr();
        TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    }
    line.receivingFor = 1;  // a frame is arriving
    bus.tickFromIsr();
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    TEST_ASSERT_TRUE(bus.replayDue());  // still due: the next tick will do
    bus.tickFromIsr();
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
}

// The interrupt comes in the middle of a get of the sketch: the frame waits.
static void test_nothing_is_replayed_during_a_get() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    fake.reg(0x182, {8, 0});
    const JacdacDevice& d = plugged(bus, line, fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    delay(100);
    line.sent.clear();
    line.onRead = [&bus] { bus.tickFromIsr(); };
    uint8_t out[2];
    uint8_t len = sizeof(out);
    TEST_ASSERT_TRUE(bus.get(d, 1, 0x182, out, len));
    line.onRead = nullptr;
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    TEST_ASSERT_EQUAL_UINT(1, framesToModules(line).size());  // the get alone
    delay(1);
    bus.tickFromIsr();
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
}

// A sensor method finds its module, then reads it: the interrupt may come between the two.
static void test_a_get_right_after_a_replayed_frame_has_its_answer() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    fake.reg(0x182, {8, 0});
    const JacdacDevice& d = plugged(bus, line, fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    delay(100);
    line.sent.clear();
    line.sentAt.clear();
    bus.tickFromIsr();
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
    uint8_t out[2] = {0, 0};
    uint8_t len = sizeof(out);
    TEST_ASSERT_TRUE(bus.get(d, 1, 0x182, out, len));
    TEST_ASSERT_EQUAL_UINT8(2, len);
    TEST_ASSERT_EQUAL_HEX8(8, out[0]);
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());  // asked once
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(JACDAC_APART_US, line.sentAt[1] - line.sentAt[0]);
}

static void test_replay_keeps_1_ms_after_a_frame_of_the_board() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    const JacdacDevice& d = plugged(bus, line, fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    delay(100);
    line.sent.clear();
    line.sentAt.clear();
    line.endedAt.clear();
    bus.command(d, 0, 0x81);
    delayMicroseconds(400);
    bus.tickFromIsr();
    TEST_ASSERT_EQUAL_UINT(1, line.sent.size());
    delayMicroseconds(JACDAC_APART_US - 400);
    bus.tickFromIsr();
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
    TEST_ASSERT_EQUAL_UINT32(JACDAC_APART_US, line.sentAt[1] - line.endedAt[0]);
}

// An object destroyed between the restart and the replay: nothing is sent, nothing dangles.
static void test_a_state_dropped_before_its_replay_sends_nothing() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("7df3a2b9c4e5f601", {SERVO, SERVO});
    fake.restarts = 5;
    line.plug(fake);
    bus.start();
    JacdacState other;
    {
        JacdacState state;
        JacdacWrite writes[3];
        memcpy(writes, RING_WRITES, sizeof(writes));
        bus.keepState(state, fake.id.data(), 1, SERVO, writes, 3);
        bus.keepState(other, fake.id.data(), 2, SERVO, RING_WRITES, 1);
        restartNow(line, fake);
        bus.poll();
        delay(100);
        TEST_ASSERT_TRUE(bus.replayDue());
    }
    sleepTicking(bus, 1200);
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());  // the one that is still there
    bus.dropState(other);
    bus.dropState(other);  // twice is harmless
    sleepTicking(bus, 2500);
    restartNow(line, fake);
    sleepTicking(bus, 3000);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
}

// A second restart less than 2 s after a replay is not lost (a module that bounces when it is
// plugged): it is replayed 2 s after the last frame of the first replay, the whole of it.
static void test_a_second_restart_within_2_s_is_replayed_2_s_after_the_replay() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    sleepTicking(bus, 350);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    const uint32_t last = line.sentAt[framesToModules(line).back()];
    line.sent.clear();
    line.sentAt.clear();
    restartNow(line, fake);
    bus.poll();  // 0.35 s after the first one
    sleepTicking(bus, 1700);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());  // not yet
    sleepTicking(bus, 600);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(JACDAC_REPLAY_APART_MS * 1000,
                                        line.sentAt[framesToModules(line)[0]] - last);
    sleepTicking(bus, 5000);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());  // once
}

// The second restart comes in the middle of the replay: the frames left do not go alone to a
// module that forgot the first ones (pixels without their cap, an output on without its angle).
static void test_a_restart_in_the_middle_of_a_replay_starts_it_all_again() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    for (int ms = 0; ms < 1200 && fake.writes.empty(); ms++) {
        sleepTicking(bus, 1);
    }
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());  // the brightness went, two frames are left
    restartNow(line, fake);
    sleepTicking(bus, 1900);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());  // no cap, no pixels alone
    sleepTicking(bus, 400);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
}

// The same when the sketch held the bus for long, so that the replay starts late.
static void test_a_restart_before_a_late_replay_gets_the_whole_of_it() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    {
        JacdacBus::Guard guard(bus);  // a long method of the sketch
        for (int ms = 0; ms < 2500; ms++) {
            delay(1);
            bus.poll();
            bus.tickFromIsr();
            if (ms == 1000) {
                restartNow(line, fake);
            }
        }
        TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    }
    sleepTicking(bus, 1200);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
}

// A replay that overloads its module makes it restart, and would be replayed for ever: after
// three replays in a row without a write of the sketch, the bus waits for the sketch.
static void test_four_restarts_in_a_row_get_three_replays() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    for (int k = 0; k < JACDAC_REPLAY_ROW; k++) {
        restartNow(line, fake);
        sleepTicking(bus, 2500);
        TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    }
    for (int k = 0; k < 3; k++) {
        restartNow(line, fake);
        sleepTicking(bus, 5000);
        TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
        TEST_ASSERT_FALSE(bus.replayDue());
    }
}

// The same count when the restarts come during the replays.
static void test_restarts_during_the_replays_are_counted_too() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    size_t frames = 0;
    restartNow(line, fake);
    for (int ms = 0; ms < 20000; ms++) {
        sleepTicking(bus, 1);
        if (!fake.writes.empty()) {  // each first frame makes it restart
            frames += fake.writes.size();
            restartNow(line, fake);
        }
    }
    TEST_ASSERT_EQUAL_UINT(JACDAC_REPLAY_ROW, frames);
    TEST_ASSERT_FALSE(bus.replayDue());
}

static void test_a_write_of_the_sketch_starts_the_count_again() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    for (int k = 0; k < JACDAC_REPLAY_ROW + 1; k++) {
        restartNow(line, fake);
        sleepTicking(bus, 2500);
    }
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);  // the sketch wrote it itself
    for (int k = 0; k < JACDAC_REPLAY_ROW; k++) {
        restartNow(line, fake);
        sleepTicking(bus, 2500);
        TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    }
    restartNow(line, fake);
    sleepTicking(bus, 2500);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
}

// The 2 s are counted from the last frame replayed, whatever the sketch wrote since.
static void test_a_write_of_the_sketch_does_not_shorten_the_2_s() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    sleepTicking(bus, 500);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    sleepTicking(bus, 500);
    restartNow(line, fake);
    bus.poll();
    sleepTicking(bus, 700);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    sleepTicking(bus, 1000);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
}

// The module is not written to at once when it announces: 50 ms after the announce was read.
static void test_the_first_replayed_frame_waits_50_ms_after_the_announce() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    sleepTicking(bus, 30);
    line.sent.clear();
    line.sentAt.clear();
    restartNow(line, fake);
    bus.poll();  // the announce is read now
    const uint32_t read = micros();
    TEST_ASSERT_FALSE(bus.replayDue());
    for (int ms = 0; ms < JACDAC_REPLAY_STEP_MS - 1; ms++) {
        delay(1);
        bus.tickFromIsr();  // even when the tick runs for another reason
    }
    TEST_ASSERT_EQUAL_UINT(0, framesToModules(line).size());
    TEST_ASSERT_FALSE(bus.replayDue());
    sleepTicking(bus, 5);
    TEST_ASSERT_EQUAL_UINT(1, framesToModules(line).size());
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(JACDAC_REPLAY_STEP_MS * 1000,
                                        line.sentAt[framesToModules(line)[0]] - read);
}

// A frame of the sketch right after a frame of a replay: 1 ms apart, as after any of its frames.
static void test_a_frame_of_the_sketch_stays_1_ms_after_a_replayed_frame() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    const JacdacDevice& d = plugged(bus, line, fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    delay(100);
    line.sent.clear();
    line.sentAt.clear();
    line.endedAt.clear();
    line.echo = false;  // only what the bus remembers of its own frame
    bus.tickFromIsr();
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
    bus.command(d, 0, 0x81);
    TEST_ASSERT_EQUAL_UINT(2, line.sent.size());
    TEST_ASSERT_EQUAL_UINT32(JACDAC_APART_US, line.sentAt[1] - line.endedAt[0]);
}

// What the sketch asks after the restart wins: the old state queued is not sent after it.
static void test_a_state_kept_after_the_restart_is_not_replayed() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    delay(100);
    TEST_ASSERT_TRUE(bus.replayDue());
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);  // the driver wrote it itself
    TEST_ASSERT_FALSE(bus.replayDue());
    sleepTicking(bus, 1200);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    restartNow(line, fake);  // 2 s are counted from a replay sent, not from one given up
    sleepTicking(bus, 1200);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
}

// The module restarts again before its second announce: it announces 1 twice (issue #767).
static void test_a_second_restart_that_announces_the_same_counter_is_replayed() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    sleepTicking(bus, 400);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    fake.restarts = 1;
    fake.writes.clear();
    line.announceAll();
    bus.poll();
    sleepTicking(bus, 2500);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
}

static void test_replay_goes_to_the_same_device_and_service_only() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    FakeJacdacDevice other = oldRing("aaaaaaaaaaaaaaaa");
    line.plug(fake);
    line.plug(other);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, other);
    sleepTicking(bus, 1200);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    TEST_ASSERT_EQUAL_UINT(0, other.writes.size());
    restartNow(line, fake);
    fake.services = {LIGHT_LEVEL};  // it comes back as another kind of module
    line.announceAll();
    sleepTicking(bus, 1200);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    // What was kept is forgotten for good: the module was not what the driver wrote to.
    fake.services = {LED};
    fake.restarts = 5;
    sleepTicking(bus, 3000);
    restartNow(line, fake);
    sleepTicking(bus, 3000);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
}

// The class is looked at before each frame, not only before the first one.
static void test_a_service_that_changes_during_a_replay_gets_no_more_frame() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    for (int ms = 0; ms < 1200 && fake.writes.empty(); ms++) {
        sleepTicking(bus, 1);
    }
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
    fake.services = {LIGHT_LEVEL};  // same restart counter: only its services change
    fake.restarts = 2;
    line.announceAll();
    sleepTicking(bus, 3000);
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
}

static void test_a_module_plugged_back_is_replayed() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    line.unplug(fake);
    sleepTicking(bus, 2500);
    TEST_ASSERT_EQUAL_UINT(0, bus.deviceCount());
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    fake.restarts = 1;
    line.plug(fake);
    sleepTicking(bus, 1200);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
}

// A module unplugged while its replay is queued: nothing goes to an absent module, and what
// was kept for it is forgotten.
static void test_a_module_gone_before_its_replay_gets_nothing() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    line.unplug(fake);
    delay(2500);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(0, bus.deviceCount());
    line.sent.clear();
    bus.tickFromIsr();  // the announce
    delay(1);
    bus.tickFromIsr();
    TEST_ASSERT_EQUAL_UINT(0, framesToModules(line).size());
    TEST_ASSERT_FALSE(bus.replayDue());
    fake.restarts = 1;
    line.plug(fake);
    sleepTicking(bus, 3000);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
}

static void test_a_write_without_length_is_skipped() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    const JacdacWrite writes[] = {
        {BRIGHT, JACDAC_SET | 0x01, 0}, {CAP, JACDAC_SET | 0x07, 2}, {IMAGE, JACDAC_SET | 0x02, 0}};
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, writes, 3);
    restartNow(line, fake);
    sleepTicking(bus, 1200);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Written>{Written(1, 0x07, {60, 0})}));
    TEST_ASSERT_FALSE(bus.replayDue());
}

// A command (the light program of a strip) and two services of one device (two servos).
static void test_commands_and_several_services_are_replayed() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("7df3a2b9c4e5f601", {SERVO, SERVO});
    fake.restarts = 5;
    line.plug(fake);
    bus.start();
    static const uint8_t first[] = {0, 0, 30, 0};
    static const uint8_t second[] = {0, 0, 60, 0};
    static const uint8_t program[] = {0xD0, 0xC0, 1, 9, 9, 9, 0xD5, 0};
    const JacdacWrite one[] = {{first, JACDAC_SET | 0x02, 4}};
    const JacdacWrite two[] = {{second, JACDAC_SET | 0x02, 4}, {program, 0x81, 8}};
    JacdacState a;
    JacdacState b;
    bus.keepState(a, fake.id.data(), 1, SERVO, one, 1);
    bus.keepState(b, fake.id.data(), 2, SERVO, two, 2);
    restartNow(line, fake);
    sleepTicking(bus, 1200);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Written>{Written(1, 0x02, {0, 0, 30, 0}),
                                                          Written(2, 0x02, {0, 0, 60, 0})}));
    TEST_ASSERT_EQUAL_UINT(1, fake.commands.size());
    TEST_ASSERT_TRUE(fake.commands[0] == Written(2, 0x81, {0xD0, 0xC0, 1, 9, 9, 9, 0xD5, 0}));
}

// Two objects on one service of one module: a single state is kept for it, the last one
// given, and it is written once.
static void test_one_state_per_service_the_last_one_kept() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    static const uint8_t red[] = {255, 0, 0};
    static const uint8_t blue[] = {0, 0, 255};
    const JacdacWrite first[] = {{red, JACDAC_SET | 0x02, 3}};
    const JacdacWrite second[] = {{blue, JACDAC_SET | 0x02, 3}};
    JacdacState a;
    JacdacState b;
    bus.keepState(a, fake.id.data(), 1, LED, first, 1);
    TEST_ASSERT_FALSE(a.displaced());
    bus.keepState(b, fake.id.data(), 1, LED, second, 1);
    TEST_ASSERT_TRUE(a.displaced());
    TEST_ASSERT_FALSE(b.displaced());
    restartNow(line, fake);
    sleepTicking(bus, 2500);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Written>{Written(1, 0x02, {0, 0, 255})}));
    bus.keepState(a, fake.id.data(), 1, LED, first, 1);  // asked again: now the one kept
    TEST_ASSERT_FALSE(a.displaced());
    TEST_ASSERT_TRUE(b.displaced());
    restartNow(line, fake);
    sleepTicking(bus, 2500);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Written>{Written(1, 0x02, {255, 0, 0})}));
}

// The state that takes the place of another one takes its 2 s and its count of replays too.
static void test_the_state_that_takes_a_service_keeps_its_2_s() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState a;
    JacdacState b;
    bus.keepState(a, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    sleepTicking(bus, 500);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    bus.keepState(b, fake.id.data(), 1, LED, RING_WRITES, 3, false);
    restartNow(line, fake);
    bus.poll();
    sleepTicking(bus, 1200);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    sleepTicking(bus, 1000);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    for (int k = 0; k < 3; k++) {  // two replays so far, and b was not written by the sketch
        restartNow(line, fake);
        bus.poll();
        sleepTicking(bus, 2500);
        TEST_ASSERT_EQUAL_UINT(k == 0 ? 3 : 0, fake.writes.size());
    }
}

// The driver could not write it all itself (a write without its acknowledgement): the bus
// writes the whole state in the background, as after a restart.
static void test_a_state_not_written_by_the_sketch_is_written_in_the_background() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, false);
    const uint32_t kept = micros();
    line.sent.clear();
    line.sentAt.clear();
    sleepTicking(bus, 1200);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(JACDAC_REPLAY_STEP_MS * 1000,
                                        line.sentAt[framesToModules(line)[0]] - kept);
    fake.writes.clear();
    // Again within 2 s: these frames are no replay of a restart, they hold nothing back.
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, false);
    sleepTicking(bus, 300);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
}

// The sketch wrote to a module that had restarted and was not heard yet: the frames written
// again in the background are lost too. Its announce read, the replay leaves a step later, not
// 2 s after those frames.
static void test_a_write_again_does_not_hold_the_replay_of_a_restart() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, false);
    sleepTicking(bus, 300);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    line.sent.clear();
    line.sentAt.clear();
    restartNow(line, fake);
    bus.poll();
    const uint32_t read = micros();
    sleepTicking(bus, 300);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
    const uint32_t waited = line.sentAt[framesToModules(line)[0]] - read;
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(JACDAC_REPLAY_STEP_MS * 1000, waited);
    TEST_ASSERT_LESS_THAN_UINT32(2 * JACDAC_REPLAY_STEP_MS * 1000, waited);
}

// But it is one of the JACDAC_REPLAY_ROW times in a row the bus writes without the sketch.
static void test_a_write_again_counts_in_the_replays_in_a_row() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, false);
    sleepTicking(bus, 300);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    for (int k = 1; k < JACDAC_REPLAY_ROW; k++) {
        restartNow(line, fake);
        sleepTicking(bus, 2500);
        TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    }
    restartNow(line, fake);
    sleepTicking(bus, 2500);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    // Nor does a write that was not acknowledged start the count again.
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, false);
    sleepTicking(bus, 2500);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
}

// A driver that wrote the start of its list with the acknowledgements, the end of it still to
// come in the same call (`whole` false): what was wanted is given up, as for a whole list, but
// the count of replays in a row goes on. Only the whole list acknowledged starts it again.
static void test_a_list_acknowledged_in_part_does_not_start_the_count_again() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    for (int k = 0; k < JACDAC_REPLAY_ROW; k++) {
        restartNow(line, fake);
        bus.poll();
        if (k == 0) {  // the driver wrote the settings itself: this replay is given up
            bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, true, false);
            TEST_ASSERT_FALSE(bus.replayDue());
            sleepTicking(bus, 2500);
            TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
        }
        bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, false);  // the image is not
        sleepTicking(bus, 2500);
        TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
        fake.writes.clear();
        bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, true, false);
    }
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, false);
    sleepTicking(bus, 2500);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());  // three in a row already
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, true);
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, false);
    sleepTicking(bus, 2500);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
}

// Less than 2 s after a replay, a write of the sketch is not acknowledged: written again a step
// later all the same. The 2 s still hold the replay of the next restart.
static void test_a_write_again_does_not_wait_for_the_2_s_of_a_replay() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    sleepTicking(bus, 500);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    fake.writes.clear();
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, false);
    sleepTicking(bus, 300);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
    restartNow(line, fake);  // 0.8 s after the replay
    bus.poll();
    sleepTicking(bus, 700);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    sleepTicking(bus, 1000);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
}

// The replay of a restart waits for its 2 s: a write of the sketch that is not acknowledged
// meanwhile does not bring it forward, and the whole list goes once.
static void test_a_write_again_does_not_bring_a_held_replay_forward() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    sleepTicking(bus, 350);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    restartNow(line, fake);
    bus.poll();
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, false);
    sleepTicking(bus, 700);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    sleepTicking(bus, 1500);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
    sleepTicking(bus, 5000);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
}

// A replay has sent its first frame when a write of the sketch is not acknowledged: the whole
// list goes again a step later, no frame of it is left out. It is still the replay of a restart:
// the next one waits for 2 s after it.
static void test_a_write_again_in_the_middle_of_a_replay_gets_the_whole_list_soon() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    for (int ms = 0; ms < 1200 && fake.writes.empty(); ms++) {
        sleepTicking(bus, 1);
    }
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
    fake.writes.clear();
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, false);
    sleepTicking(bus, 300);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
    const uint32_t last = line.sentAt[framesToModules(line).back()];
    line.sent.clear();
    line.sentAt.clear();
    restartNow(line, fake);
    bus.poll();
    sleepTicking(bus, 1500);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    sleepTicking(bus, 1000);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(JACDAC_REPLAY_APART_MS * 1000,
                                        line.sentAt[framesToModules(line)[0]] - last);
}

// The clock of the board wraps between a replay and the restart that follows it: the 2 s hold.
static void test_the_2_s_of_a_replay_hold_across_the_wrap_of_the_clock() {
    millisClock() = 0xFFFFFFFFu - JACDAC_DISCOVERY_MS - 1000;
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    sleepTicking(bus, 350);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
    restartNow(line, fake);
    bus.poll();
    sleepTicking(bus, 500);
    TEST_ASSERT_TRUE(millis() > 0xF0000000u);  // the replay waits for a time past the wrap
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    sleepTicking(bus, 700);
    TEST_ASSERT_TRUE(millis() < 100000);  // the clock did wrap, and the replay still waits
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    sleepTicking(bus, 1200);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, false);  // and a write again
    fake.writes.clear();
    sleepTicking(bus, 300);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
}

// A restart was seen, then the driver could not write: what was queued stays queued.
static void test_a_state_not_written_after_a_restart_stays_due() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, false);
    sleepTicking(bus, 1200);
    TEST_ASSERT_TRUE(fake.writes == RING_WRITTEN);
}

// Not written, again and again, without the module answering: three replays, then nothing.
static void test_states_never_written_by_the_sketch_are_replayed_three_times() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    size_t frames = 0;
    for (int k = 0; k < 6; k++) {
        bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3, false);
        sleepTicking(bus, 2500);
        frames += fake.writes.size();
        fake.writes.clear();
    }
    TEST_ASSERT_EQUAL_UINT(3 * JACDAC_REPLAY_ROW, frames);
}

// By device and service, for a driver that shares something between its modules.
static void test_the_state_of_a_service_can_be_dropped_by_its_place() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("7df3a2b9c4e5f601", {SERVO, SERVO});
    fake.restarts = 5;
    line.plug(fake);
    bus.start();
    JacdacState a;
    JacdacState b;
    bus.keepState(a, fake.id.data(), 1, SERVO, RING_WRITES, 1);
    bus.keepState(b, fake.id.data(), 2, SERVO, RING_WRITES, 2);
    bus.dropState(fake.id.data(), 2);
    bus.dropState(fake.id.data(), 2);  // twice is harmless
    restartNow(line, fake);
    sleepTicking(bus, 1200);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Written>{Written(1, 0x01, {26})}));
    TEST_ASSERT_FALSE(b.displaced());  // dropped, not replaced by another object
}

// A state moved to another service starts with a new count and no 2 s to wait.
static void test_a_state_moved_to_another_service_starts_afresh() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("7df3a2b9c4e5f601", {SERVO, SERVO});
    fake.restarts = 5;
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, SERVO, RING_WRITES, 1);
    restartNow(line, fake);
    bus.poll();
    sleepTicking(bus, 300);
    TEST_ASSERT_EQUAL_UINT(1, fake.writes.size());
    bus.keepState(state, fake.id.data(), 2, SERVO, RING_WRITES, 1);
    restartNow(line, fake);
    bus.poll();
    sleepTicking(bus, 300);
    TEST_ASSERT_TRUE(fake.writes == (std::vector<Written>{Written(2, 0x01, {26})}));
}

static void test_attach_forgets_the_states() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);
    restartNow(line, fake);
    bus.poll();
    bus.attach(line);
    bus.start();
    TEST_ASSERT_FALSE(bus.replayDue());
    restartNow(line, fake);
    sleepTicking(bus, 1200);
    TEST_ASSERT_EQUAL_UINT(0, fake.writes.size());
    bus.keepState(state, fake.id.data(), 1, LED, RING_WRITES, 3);  // kept again: listed again
    sleepTicking(bus, 2000);
    restartNow(line, fake);
    sleepTicking(bus, 1200);
    TEST_ASSERT_EQUAL_UINT(3, fake.writes.size());
}

// The largest frame, the image of a strip of 75 LEDs: 230 bytes of light program.
static void test_the_longest_write_fits_in_a_frame() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake = oldRing();
    line.plug(fake);
    bus.start();
    static uint8_t program[230];
    memset(program, 7, sizeof(program));
    const JacdacWrite writes[] = {{program, 0x81, sizeof(program)}};
    JacdacState state;
    bus.keepState(state, fake.id.data(), 1, LED, writes, 1);
    restartNow(line, fake);
    sleepTicking(bus, 1200);
    TEST_ASSERT_EQUAL_UINT(1, fake.commands.size());
    TEST_ASSERT_TRUE(std::get<2>(fake.commands[0]) == Bytes(230, 7));
}

static void test_a_brain_is_not_a_device() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    bus.start();  // the board hears its own announces
    FakeJacdacDevice brain("4ce6cf2f4c931c3f", {});
    line.plug(brain);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(0, bus.deviceCount());
}

// A frame of `id` whose data bytes are `body`, with the right CRC: the packets are written by
// hand, a size byte may lie.
static Bytes frameOf(const Bytes& id, uint8_t flags, const Bytes& body) {
    Bytes frame = {0, 0, static_cast<uint8_t>(body.size()), flags};
    frame.insert(frame.end(), id.begin(), id.end());
    frame.insert(frame.end(), body.begin(), body.end());
    const uint16_t crc = fakeJacdacCrc(frame, 2);
    frame[0] = static_cast<uint8_t>(crc & 0xFF);
    frame[1] = static_cast<uint8_t>(crc >> 8);
    return frame;
}

// A module whose frames carry more than they should: flags added to each of them (the announces
// too), bits added to the service index of what it answers and tells.
struct OddJacdacDevice : FakeJacdacDevice {
    uint8_t flags = 0;
    uint8_t indexBits = 0;

    using FakeJacdacDevice::FakeJacdacDevice;

    Bytes odd(Bytes frame) const {
        frame[3] |= flags;
        frame[13] |= indexBits;
        const uint16_t crc = fakeJacdacCrc(frame, 2);
        frame[0] = static_cast<uint8_t>(crc & 0xFF);
        frame[1] = static_cast<uint8_t>(crc >> 8);
        return frame;
    }

    std::vector<Bytes> handle(const Bytes& data) override {
        std::vector<Bytes> out = FakeJacdacDevice::handle(data);
        for (Bytes& frame : out) {
            frame = odd(frame);
        }
        return out;
    }
};

// A sensor that answers a get of its reading with a packet longer than its frame.
struct LongReplySensor : FakeJacdacDevice {
    int asked = 0;

    using FakeJacdacDevice::FakeJacdacDevice;

    std::vector<Bytes> handle(const Bytes& data) override {
        if (Bytes(data.begin() + 4, data.begin() + 12) == id && data[14] == 0x01 &&
            data[15] == 0x11) {
            asked++;
            // 6 bytes said, 4 there.
            return {frameOf(id, 0x00, {0x06, data[13], 0x01, 0x11, 0xD1, 0xD2, 0xD3, 0xD4})};
        }
        return FakeJacdacDevice::handle(data);
    }
};

// A packet that says more bytes than its frame holds is dropped, not cut to the frame
// (jacdac-ts, frameToPackets).
// Twin: test_packet_longer_than_its_frame_is_dropped_mock.
static void test_a_packet_longer_than_its_frame_is_dropped() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    plugged(bus, line, fake);
    Seen seen;
    TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &seen));
    // An event: 8 bytes said, 4 there.
    line.inject(frameOf(fake.id, 0x00, {0x08, 0x01, 0x01, 0x81, 0xA1, 0xA2, 0xA3, 0xA4}));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(0, seen.codes.size());
}

// An announce longer than its frame makes no device: its services would be bytes of another
// frame.
// Twin: test_announce_longer_than_its_frame_makes_no_device_mock.
static void test_an_announce_longer_than_its_frame_makes_no_device() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    const Bytes id = fakeJacdacHex("0102030405060708");
    // 12 bytes said, 8 there: the restart counter and one service.
    const Bytes tooLong = {0x0C, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x63, 0xA2, 0x73, 0x14};
    line.inject(frameOf(id, 0x00, tooLong));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(0, bus.deviceCount());
    Bytes whole = tooLong;  // the same announce saying its 8 bytes is read
    whole[0] = 0x08;
    line.inject(frameOf(id, 0x00, whole));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
}

// The bus still hears the frames that follow a packet longer than its frame.
// Twin: test_frame_after_a_packet_longer_than_its_frame_is_heard_mock.
static void test_a_frame_after_a_packet_longer_than_its_frame_is_heard() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    plugged(bus, line, fake);
    Seen seen;
    TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &seen));
    line.inject(frameOf(fake.id, 0x00, {0x08, 0x01, 0x01, 0x81, 0xA1, 0xA2, 0xA3, 0xA4}));
    line.emit(fake, 1, 0x01, {0x07});  // right after it, in the same read
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, seen.codes.size());
    TEST_ASSERT_TRUE(seen.payloads[0] == Bytes{0x07});
    line.inject(frameOf(fake.id, 0x00, {0xC8, 0x01, 0x02, 0x82, 0xB1, 0xB2, 0xB3, 0xB4}));
    bus.poll();
    line.emit(fake, 1, 0x02);  // and in a later one
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(2, seen.codes.size());
    TEST_ASSERT_EQUAL_UINT8(0x02, seen.codes[1]);
}

// The packets before it in the same frame are delivered; it and what follows are not, and no
// byte of an earlier frame is taken for its payload.
// Twin: test_packet_longer_than_its_frame_ends_the_frame_mock.
static void test_packets_before_one_longer_than_the_frame_are_delivered() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    plugged(bus, line, fake);
    Seen seen;
    TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &seen));
    // An earlier frame, of another module, full of 0xEE: what a reused buffer would still hold.
    line.inject(
        fakeJacdacFrame(fakeJacdacHex("0102030405060708"), 0x00, 5, 0x1101, Bytes(200, 0xEE)));
    bus.poll();
    Bytes body = {0x02, 0x01, 0x01, 0x81, 0x10, 0x20, 0x00, 0x00};  // event 1, 2 bytes
    const Bytes tooLong = {0xC8, 0x01, 0x02, 0x82, 0xB1, 0xB2, 0xB3, 0xB4};
    const Bytes after = {0x00, 0x01, 0x03, 0x83};
    body.insert(body.end(), tooLong.begin(), tooLong.end());  // event 2: 200 bytes said, 4 there
    body.insert(body.end(), after.begin(), after.end());      // event 3, after it
    line.inject(frameOf(fake.id, 0x00, body));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, seen.codes.size());
    TEST_ASSERT_EQUAL_UINT8(0x01, seen.codes[0]);
    TEST_ASSERT_EQUAL_UINT(2, seen.payloads[0].size());
    TEST_ASSERT_EQUAL_HEX8(0x10, seen.payloads[0][0]);
    TEST_ASSERT_EQUAL_HEX8(0x20, seen.payloads[0][1]);
    for (const Bytes& payload : seen.payloads) {
        for (uint8_t b : payload) {
            TEST_ASSERT_NOT_EQUAL(0xEE, b);
        }
    }
}

// A get waits for its reply: a reply longer than its frame is not one.
// Twin: test_get_is_not_answered_by_a_packet_longer_than_its_frame_mock.
static void test_get_is_not_satisfied_by_a_reply_longer_than_its_frame() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    LongReplySensor fake("e031165675cb77ef", {LIGHT_LEVEL});
    const JacdacDevice& light = plugged(bus, line, fake);
    uint8_t out[8] = {};
    uint8_t len = sizeof(out);
    TEST_ASSERT_FALSE(bus.get(light, 1, 0x101, out, len));
    TEST_ASSERT_TRUE(fake.asked >= 1);  // it did answer
}

// One packet, written by hand: `said` is the size it declares when it is not the one of
// `payload`, and the last packet of a frame may do without its padding.
static Bytes packetOf(uint8_t index, uint16_t command, const Bytes& payload = {}, bool pad = true,
                      int said = -1) {
    Bytes packet = {static_cast<uint8_t>(said < 0 ? static_cast<int>(payload.size()) : said), index,
                    static_cast<uint8_t>(command & 0xFF), static_cast<uint8_t>(command >> 8)};
    packet.insert(packet.end(), payload.begin(), payload.end());
    while (pad && packet.size() % 4) {
        packet.push_back(0);
    }
    return packet;
}

static Bytes joined(const std::vector<Bytes>& parts) {
    Bytes all;
    for (const Bytes& part : parts) {
        all.insert(all.end(), part.begin(), part.end());
    }
    return all;
}

// One byte too many is too many.
// Twin: test_packet_one_byte_longer_than_its_frame_is_dropped_mock.
static void test_a_packet_one_byte_longer_than_its_frame_is_dropped() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    plugged(bus, line, fake);
    Seen seen;
    TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &seen));
    // An event: 5 bytes said, 4 there.
    line.inject(frameOf(fake.id, 0x00, packetOf(1, 0x8101, {0x01, 0x02, 0x03, 0x04}, true, 5)));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(0, seen.codes.size());
    line.emit(fake, 1, 0x01);  // the real one, same counter: heard
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, seen.codes.size());
    TEST_ASSERT_EQUAL_UINT(0, seen.payloads[0].size());
}

// The size compared to the frame is the one of the payload, not the padded one (jacdac-ts).
// Twin: test_last_packet_without_padding_is_delivered_mock.
static void test_the_last_packet_without_padding_is_delivered() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
    plugged(bus, line, fake);
    Seen seen;
    TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &seen));
    const Bytes payload = {0x01, 0x02, 0x03, 0x04, 0x05};
    line.inject(frameOf(fake.id, 0x00, packetOf(1, 0x8101, payload, false)));  // 9 bytes of data
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, seen.codes.size());
    TEST_ASSERT_EQUAL_UINT8(0x01, seen.codes[0]);
    TEST_ASSERT_TRUE(seen.payloads[0] == payload);
}

// One to three bytes after a whole packet: no room for the header of another one. The whole
// packet is delivered, and the bytes that follow the frame on the line are not read as the end
// of that header.
// Twin: test_packet_cut_in_its_header_is_dropped_mock.
static void test_a_packet_cut_in_its_header_is_dropped() {
    const Bytes second = packetOf(1, 0x8202);  // an event after the first one, were it whole
    for (size_t inside = 1; inside <= 3; inside++) {
        FakeJacdacLine line;
        JacdacBus bus;
        bus.attach(line);
        FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
        plugged(bus, line, fake);
        Seen seen;
        TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &seen));
        const Bytes payload = {0x11, 0x22, 0x33, 0x44};
        const Bytes cut(second.begin(), second.begin() + inside);
        line.inject(frameOf(fake.id, 0x00, joined({packetOf(1, 0x8101, payload), cut})));
        line.inject(Bytes(second.begin() + inside, second.end()), false);  // right after the frame
        bus.poll();
        TEST_ASSERT_EQUAL_UINT(1, seen.codes.size());
        TEST_ASSERT_EQUAL_UINT8(0x01, seen.codes[0]);
        TEST_ASSERT_TRUE(seen.payloads[0] == payload);
        TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
    }
}

// A frame of two or three packets, the last one without its padding: all delivered, in order,
// each with its own bytes.
static void test_every_packet_of_a_frame_is_delivered() {
    const Bytes first = {0x11, 0x22};
    const Bytes second = {0x01, 0x02, 0x03, 0x04, 0x05};
    const Bytes third = {0xC1, 0xC2, 0xC3};
    for (const size_t count : {2u, 3u}) {
        FakeJacdacLine line;
        JacdacBus bus;
        bus.attach(line);
        FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
        plugged(bus, line, fake);
        Seen seen;
        TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &seen));
        std::vector<Bytes> packets = {packetOf(1, 0x8101, first),
                                      packetOf(1, 0x8202, second, count == 3)};
        if (count == 3) {
            packets.push_back(packetOf(1, 0x8303, third, false));
        }
        line.inject(frameOf(fake.id, 0x00, joined(packets)));
        bus.poll();
        TEST_ASSERT_EQUAL_UINT(count, seen.codes.size());
        TEST_ASSERT_EQUAL_UINT8(0x01, seen.codes[0]);
        TEST_ASSERT_TRUE(seen.payloads[0] == first);
        TEST_ASSERT_EQUAL_UINT8(0x02, seen.codes[1]);
        TEST_ASSERT_TRUE(seen.payloads[1] == second);
        if (count == 3) {
            TEST_ASSERT_EQUAL_UINT8(0x03, seen.codes[2]);
            TEST_ASSERT_TRUE(seen.payloads[2] == third);
        }
    }
}

// Words of zeros after the last packet are empty packets of the control service, command 0: an
// announce without a service, which makes no device. The packet before them is delivered once.
// Twin: test_zero_bytes_after_the_last_packet_change_nothing_mock.
static void test_zero_bytes_after_the_last_packet_change_nothing() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice fake("5bed83affb0c5dae", {BUTTON});  // heard, but not in the table
    Seen seen;
    TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &seen));
    line.inject(frameOf(fake.id, 0x00, joined({packetOf(1, 0x8101, {0x07}), Bytes(8, 0x00)})));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, seen.codes.size());
    TEST_ASSERT_EQUAL_UINT8(0x01, seen.codes[0]);
    TEST_ASSERT_TRUE(seen.payloads[0] == Bytes{0x07});
    TEST_ASSERT_EQUAL_UINT(0, bus.deviceCount());
    plugged(bus, line, fake);  // its real announce is read: one device, one service
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
    line.inject(frameOf(fake.id, 0x00, joined({packetOf(1, 0x8202, {0x08}), Bytes(8, 0x00)})));
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(2, seen.codes.size());
    TEST_ASSERT_EQUAL_UINT8(1, bus.device(0).serviceCount);  // and the zeros do not empty it
}

// What frames carrying `flags` change, the twin of _flagged() in
// test_jacdac_frame_checks_mock.py: an announce (a device made), an event of a module heard (a
// handler called, its counter kept), the reply to a get, the ack of a set, and the number of
// frames the board sends meanwhile.
struct FlagBench {
    FakeJacdacLine line;
    JacdacBus bus;
    OddJacdacDevice newcomer{"943aa9036cc36b98", {LED}};
    OddJacdacDevice button{"5bed83affb0c5dae", {BUTTON}};
    OddJacdacDevice light{"e031165675cb77ef", {LIGHT_LEVEL}};
    Seen seen;

    FlagBench() { bus.attach(line); }

    /// The names of what changed, each followed by a space: empty when nothing did.
    std::string changed(uint8_t flags) {
        std::string what;
        // An announce: no device made.
        newcomer.flags = flags;
        line.inject(newcomer.odd(newcomer.announce()));
        bus.poll();
        if (bus.deviceCount() != 0) {
            what += "device ";
        }
        // An event of a module heard: no handler called, no counter kept.
        plugged(bus, line, button);  // a plain announce
        TEST_ASSERT_TRUE(bus.subscribe(button.id.data(), 1, record, &seen));
        button.flags = flags;
        const Bytes marked = button.odd(button.event(1, 0x01, {0x07}));
        button.counter--;
        line.inject(marked);
        bus.poll();
        if (!seen.codes.empty()) {
            what += "event ";
        }
        line.emit(button, 1, 0x01, {}, 1);  // the real one, same counter: still new
        bus.poll();
        if (seen.codes.size() != 1 || seen.codes[0] != 0x01 || !seen.payloads[0].empty()) {
            what += "counter ";
        }
        // The reply to a get, and the ack of a set: neither taken.
        light.reg(0x101, {0x00, 0x80});
        const JacdacDevice sensor = plugged(bus, line, light);  // a plain announce
        light.flags = flags;
        uint8_t out[8];
        uint8_t len = sizeof(out);
        if (bus.get(sensor, 1, 0x101, out, len)) {
            what += "reply ";
        }
        const uint8_t value = 0x01;
        if (bus.set(sensor, 1, 0x01, &value, 1)) {  // `sensor` is a copy: not mute
            what += "ack ";
        }
        // Nothing sent but the three tries of the get and of the set.
        if (line.sent.size() != 2 * (JACDAC_RETRIES + 1)) {
            what += "sent ";
        }
        return what;
    }

    /// After such frames, the bus still hears the real ones.
    void assertStillWorks() {
        newcomer.flags = button.flags = light.flags = 0;
        delay(600);  // the next announce of the sensor: no longer mute
        bus.poll();
        TEST_ASSERT_EQUAL_UINT(2, bus.deviceCount());
        uint8_t out[8];
        uint8_t len = sizeof(out);
        TEST_ASSERT_TRUE(bus.get(*bus.find(light.id.data()), 1, 0x101, out, len));
        TEST_ASSERT_EQUAL_UINT8(2, len);
        TEST_ASSERT_EQUAL_HEX8(0x80, out[1]);
        const size_t heard = seen.codes.size();
        line.emit(button, 1, 0x02);
        bus.poll();
        TEST_ASSERT_EQUAL_UINT(heard + 1, seen.codes.size());
        line.plug(newcomer);
        bus.poll();
        TEST_ASSERT_EQUAL_UINT(3, bus.deviceCount());
    }
};

// Flag 0x80 (vNext): the frame may have another layout, jacdac-c drops it whole
// (jd_physical.c, jd_rx_completed). No device, no event, no counter kept, no reply, no ack,
// nothing sent but the tries of the get and of the set; and the bus still works after them.
// Twin: test_frame_with_the_vnext_flag_changes_nothing_mock.
static void test_a_frame_with_the_reserved_flag_changes_nothing() {
    FlagBench bench;
    TEST_ASSERT_EQUAL_STRING("", bench.changed(JACDAC_VNEXT_FLAG).c_str());
    bench.assertStillWorks();
}

// Flag 0x04: the identifier is a service class, not a device (jacdac-c, jd_client_handle_packet;
// jacdac-ts, processPacketCore). Such a frame is never a report, an event or an ack of a module,
// even without the command flag.
// Twin: test_report_with_the_service_class_flag_changes_nothing_mock.
static void test_a_report_with_the_class_flag_changes_nothing() {
    FlagBench bench;
    TEST_ASSERT_EQUAL_STRING("", bench.changed(JACDAC_CLASS_FLAG).c_str());
    bench.assertStillWorks();
}

// The same two flags with the command flag: 0x05 is what the board itself broadcasts, 0x81 a
// command in the other layout. Nothing changes either.
static void test_frames_with_these_flags_and_the_command_flag_change_nothing() {
    for (const uint8_t flags : {0x05, 0x81}) {
        FlagBench bench;
        TEST_ASSERT_EQUAL_STRING("", bench.changed(flags).c_str());
        bench.assertStillWorks();
    }
}

// A frame with the flag 0x80 is skipped whole: its bytes are not searched for another frame.
// Here they are the announce of another module, CRC and all.
// Twin: test_frame_with_the_vnext_flag_is_skipped_whole_mock.
static void test_a_frame_with_the_reserved_flag_is_skipped_whole() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    FakeJacdacDevice inside("0102030405060708", {BUTTON});
    const Bytes outer = frameOf(fakeJacdacHex("1112131415161718"), 0x80, inside.announce());
    line.inject(outer);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(0, bus.deviceCount());
    line.inject(inside.announce());  // the same announce, alone on the line, is read
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
}

// The control of the tests above: the same frames without these flags (0x00, what a module
// sets), or with a flag that says nothing of the layout (0x02 asks for an ack; 0x08, 0x10 and
// 0x20 have no meaning yet; 0x40 marks a loopback), change everything. The tests above are not
// green for another reason.
// Twin: test_frames_without_these_flags_do_change_something_mock.
static void test_frames_without_these_flags_do_change_something() {
    for (const uint8_t flags : {0x00, 0x02, 0x08, 0x10, 0x20, 0x40}) {
        FlagBench bench;
        TEST_ASSERT_EQUAL_STRING("device event counter reply ack sent ",
                                 bench.changed(flags).c_str());
    }
}

// The service index is the low six bits of its byte (jacdac-ts, Packet.serviceIndex): an event,
// a reply, an ack and an announce are read as such whatever the two high bits. jacdac-c masks
// the index of an event and of a reply only; the rule here is jacdac-ts, masked everywhere.
// Twin: test_event_with_a_high_bit_in_its_service_index_is_heard_mock.
static void test_event_with_a_high_bit_in_its_service_index_is_heard() {
    for (const uint8_t bits : {0x40, 0x80, 0xC0}) {
        FakeJacdacLine line;
        JacdacBus bus;
        bus.attach(line);
        OddJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
        plugged(bus, line, fake);
        fake.indexBits = bits;
        Seen seen;
        TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, record, &seen));
        line.inject(fake.odd(fake.event(1, 0x01, {0x07})));
        bus.poll();
        TEST_ASSERT_EQUAL_UINT(1, seen.codes.size());
        TEST_ASSERT_EQUAL_UINT8(0x01, seen.codes[0]);
        TEST_ASSERT_TRUE(seen.payloads[0] == Bytes{0x07});
    }
}

// Twin: test_reply_with_a_high_bit_in_its_service_index_is_taken_mock.
static void test_reply_with_a_high_bit_in_its_service_index_is_taken() {
    for (const uint8_t bits : {0x40, 0x80, 0xC0}) {
        FakeJacdacLine line;
        JacdacBus bus;
        bus.attach(line);
        OddJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
        fake.reg(0x101, {0x00, 0x80});
        const JacdacDevice light = plugged(bus, line, fake);
        fake.indexBits = bits;
        uint8_t out[8] = {};
        uint8_t len = sizeof(out);
        TEST_ASSERT_TRUE(bus.get(light, 1, 0x101, out, len));
        TEST_ASSERT_EQUAL_UINT8(2, len);
        TEST_ASSERT_EQUAL_HEX8(0x00, out[0]);
        TEST_ASSERT_EQUAL_HEX8(0x80, out[1]);
        TEST_ASSERT_EQUAL_UINT(1, line.sent.size());  // answered at the first frame
    }
}

// The ack, 0x3F: 0x7F, 0xBF and 0xFF are acks too.
// Twin: test_ack_with_a_high_bit_in_its_service_index_is_taken_mock.
static void test_ack_with_a_high_bit_in_its_service_index_is_taken() {
    for (const uint8_t bits : {0x40, 0x80, 0xC0}) {
        FakeJacdacLine line;
        JacdacBus bus;
        bus.attach(line);
        OddJacdacDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
        const JacdacDevice light = plugged(bus, line, fake);
        fake.indexBits = bits;
        const uint8_t value = 0x01;
        TEST_ASSERT_TRUE(bus.set(light, 1, 0x01, &value, 1));
        TEST_ASSERT_EQUAL_UINT(1, line.sent.size());  // acked at the first frame
    }
}

// The control service, 0: 0x40, 0x80 and 0xC0 with the command 0 are announces too.
// Twin: test_announce_with_a_high_bit_in_its_service_index_is_read_mock.
static void test_announce_with_a_high_bit_in_its_service_index_is_read() {
    for (const uint8_t bits : {0x40, 0x80, 0xC0}) {
        FakeJacdacLine line;
        JacdacBus bus;
        bus.attach(line);
        OddJacdacDevice fake("5bed83affb0c5dae", {BUTTON});
        fake.indexBits = bits;
        line.inject(fake.odd(fake.announce()));
        bus.poll();
        TEST_ASSERT_EQUAL_UINT(1, bus.deviceCount());
        TEST_ASSERT_EQUAL_STRING("5bed83affb0c5dae", hexId(bus.device(0)).c_str());
        TEST_ASSERT_EQUAL_UINT8(1, bus.device(0).serviceCount);
        TEST_ASSERT_EQUAL_HEX32(BUTTON, bus.device(0).services[0]);
    }
}

// A module that acks with another service index than 0x3F.
struct AckIndexDevice : FakeJacdacDevice {
    uint8_t ackIndex = JACDAC_ACK_INDEX;

    using FakeJacdacDevice::FakeJacdacDevice;

    std::vector<Bytes> handle(const Bytes& data) override {
        std::vector<Bytes> out = FakeJacdacDevice::handle(data);
        for (Bytes& frame : out) {
            if (frame[13] == JACDAC_ACK_INDEX) {
                frame = frameOf(id, 0x00, packetOf(ackIndex, frame[14] | frame[15] << 8));
            }
        }
        return out;
    }
};

// 0x3F and 0 are not changed by the mask; 0x3E (pipes) is no ack, with or without high bits.
// Twin: test_acks_and_the_control_service_keep_their_index_mock.
static void test_acks_and_the_control_service_keep_their_index() {
    for (const uint8_t pipes : {0x3E, 0x7E, 0xBE, 0xFE}) {
        FakeJacdacLine line;
        JacdacBus bus;
        bus.attach(line);
        AckIndexDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
        const JacdacDevice light = plugged(bus, line, fake);
        TEST_ASSERT_EQUAL_UINT8(1, light.serviceCount);
        TEST_ASSERT_EQUAL_HEX32(LIGHT_LEVEL, light.services[0]);
        const uint8_t value = 0x01;
        fake.ackIndex = pipes;
        TEST_ASSERT_FALSE(bus.set(light, 1, 0x01, &value, 1));
        TEST_ASSERT_EQUAL_UINT(JACDAC_RETRIES + 1, fake.writes.size());  // it did answer each
        fake.ackIndex = JACDAC_ACK_INDEX;
        TEST_ASSERT_TRUE(bus.set(light, 1, 0x01, &value, 1));  // `light` is a copy: not mute
    }
}

static JacdacBus untouched;  // no test uses it

// Every sketch that includes STeaMi.h holds the bus: a value other than zero in it would keep a
// copy of the whole object, 3.1 KB, in the flash.
static void test_a_new_bus_is_all_zeros() {
    static const uint8_t zeros[sizeof(JacdacBus)] = {};
    TEST_ASSERT_EQUAL_MEMORY(zeros, &untouched, sizeof(untouched));
}

static std::vector<std::string> logged;
static std::vector<std::string> onSerial;

void jacdacSerialLog(const char* line) {  // instead of the empty one of the native build
    onSerial.push_back(line);
}

static void test_messages_go_to_serial_by_default() {
    JacdacBus bus;
    onSerial.clear();
    bus.log("one");
    bus.say("Light Sensor", "not found", "J01");
    TEST_ASSERT_EQUAL_UINT(2, onSerial.size());
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Light Sensor: not found (J01)", onSerial[1].c_str());
}

static void test_the_logger_can_be_replaced_or_removed() {
    JacdacBus bus;
    logged.clear();
    onSerial.clear();
    bus.setLogger([](const char* line) { logged.push_back(line); });
    bus.log("one");
    bus.say("Light Sensor", "not found", "J01");
    bus.setLogger(nullptr);
    bus.log("nowhere");
    bus.say("Light Sensor", "not found", "J01");
    TEST_ASSERT_EQUAL_UINT(0, onSerial.size());
    TEST_ASSERT_EQUAL_UINT(2, logged.size());
    TEST_ASSERT_EQUAL_STRING("one", logged[0].c_str());
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Light Sensor: not found (J01)", logged[1].c_str());
}

// A module that tells an event just before it answers a frame of the board, or just after.
struct TellingDevice : FakeJacdacDevice {
    using FakeJacdacDevice::FakeJacdacDevice;
    bool before = true;

    std::vector<Bytes> handle(const Bytes& data) override {
        std::vector<Bytes> out = FakeJacdacDevice::handle(data);
        if (!out.empty()) {
            out.insert(before ? out.begin() : out.end(), event(1, 0x01));
        }
        return out;
    }
};

struct OnceInHandler {
    JacdacBus* bus;
    const JacdacDevice* device;
    int calls;
    int value;
};

static void readAnotherOnce(void* ctx, uint8_t, const uint8_t*, uint8_t) {
    OnceInHandler* once = static_cast<OnceInHandler*>(ctx);
    if (once->calls++ == 0) {
        once->value = got(*once->bus, *once->device, 1, 0x102);
    }
}

static void writeAnotherOnce(void* ctx, uint8_t, const uint8_t*, uint8_t) {
    OnceInHandler* once = static_cast<OnceInHandler*>(ctx);
    if (once->calls++ == 0) {
        const uint8_t value = 2;
        once->value = once->bus->set(*once->device, 1, 0x02, &value, 1) ? 1 : 0;
    }
}

// Issue #765: the get in progress gave the value of the other register, and kept it.
static void test_a_get_in_a_handler_leaves_the_one_in_progress() {
    for (const bool before : {true, false}) {
        FakeJacdacLine line;
        JacdacBus bus;
        bus.attach(line);
        TellingDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
        fake.before = before;
        fake.reg(0x101, {0x34}).reg(0x102, {0x77});
        const JacdacDevice& light = plugged(bus, line, fake);
        OnceInHandler once = {&bus, &light, 0, -1};
        TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, readAnotherOnce, &once));
        TEST_ASSERT_EQUAL_INT(0x34, got(bus, light, 1, 0x101));
        TEST_ASSERT_EQUAL_INT(0x77, once.value);
        TEST_ASSERT_EQUAL_INT(0x34, got(bus, light, 1, 0x101));  // the value kept
        TEST_ASSERT_FALSE(light.mute);
    }
}

static void test_a_set_in_a_handler_leaves_the_one_in_progress() {
    for (const bool before : {true, false}) {
        FakeJacdacLine line;
        JacdacBus bus;
        bus.attach(line);
        TellingDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
        fake.before = before;
        const JacdacDevice& light = plugged(bus, line, fake);
        OnceInHandler once = {&bus, &light, 0, -1};
        TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, writeAnotherOnce, &once));
        const uint8_t value = 1;
        TEST_ASSERT_TRUE(bus.set(light, 1, 0x01, &value, 1));
        TEST_ASSERT_EQUAL_INT(1, once.value);
        TEST_ASSERT_FALSE(light.mute);
    }
}

// It acknowledges the writes of the register 0x02 only, and tells an event before.
struct HalfDeafDevice : TellingDevice {
    using TellingDevice::TellingDevice;

    std::vector<Bytes> handle(const Bytes& data) override {
        acks = data[14] == 0x02;
        std::vector<Bytes> out = TellingDevice::handle(data);
        return out.empty() ? std::vector<Bytes>{event(1, 0x01)} : out;
    }
};

// The acknowledgement of the set of the handler is not the one of the set in progress.
static void test_a_set_in_a_handler_does_not_acknowledge_the_one_in_progress() {
    FakeJacdacLine line;
    JacdacBus bus;
    bus.attach(line);
    HalfDeafDevice fake("e031165675cb77ef", {LIGHT_LEVEL});
    const JacdacDevice& light = plugged(bus, line, fake);
    OnceInHandler once = {&bus, &light, 0, -1};
    TEST_ASSERT_TRUE(bus.subscribe(fake.id.data(), 1, writeAnotherOnce, &once));
    const uint8_t value = 1;
    TEST_ASSERT_FALSE(bus.set(light, 1, 0x01, &value, 1));
    TEST_ASSERT_EQUAL_INT(1, once.value);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_send_writes_the_packed_frame);
    RUN_TEST(test_send_waits_for_a_frame_being_received);
    RUN_TEST(test_a_frame_starts_1_ms_after_the_frame_sent_before);
    RUN_TEST(test_the_bus_remembers_the_end_of_its_own_frame);
    RUN_TEST(test_the_bus_looks_again_after_the_wait_of_1_ms);
    RUN_TEST(test_a_frame_goes_out_at_once_after_a_frame_of_a_module);
    RUN_TEST(test_a_frame_goes_out_at_once_on_a_line_at_rest);
    RUN_TEST(test_a_frame_goes_out_once_the_line_stayed_quiet);
    RUN_TEST(test_a_frame_of_a_module_starting_in_the_window_holds_the_send);
    RUN_TEST(test_the_start_gap_of_a_module_holds_the_send);
    RUN_TEST(test_without_the_window_the_start_gap_is_not_seen);
    RUN_TEST(test_frames_stay_1_ms_apart_across_the_wrap_of_the_clock);
    RUN_TEST(test_poll_fills_the_table_from_bench_announces);
    RUN_TEST(test_frame_split_across_polls_is_kept);
    RUN_TEST(test_frame_split_across_three_reads);
    RUN_TEST(test_noise_and_bad_crc_are_skipped);
    RUN_TEST(test_receive_buffer_stays_bounded);
    RUN_TEST(test_own_echo_is_not_an_announce);
    RUN_TEST(test_power_shutdown_frame_is_ignored);
    RUN_TEST(test_device_gone_after_2_s);
    RUN_TEST(test_device_kept_while_it_announces);
    RUN_TEST(test_millis_wrap_keeps_devices);
    RUN_TEST(test_start_broadcasts_services_and_waits);
    RUN_TEST(test_get_returns_the_report);
    RUN_TEST(test_get_drops_a_reply_longer_than_the_norm);
    RUN_TEST(test_get_ignores_own_echo);
    RUN_TEST(test_get_times_out_within_budget);
    RUN_TEST(test_a_port_tells_no_stretched_gap_by_default);
    RUN_TEST(test_a_start_gap_is_stretched_past_its_slack);
    RUN_TEST(test_a_tick_that_waits_is_counted_in_the_time_of_a_gap);
    RUN_TEST(test_get_and_set_fail_without_a_port);
    RUN_TEST(test_get_sends_again_a_frame_whose_start_gap_was_stretched);
    RUN_TEST(test_get_makes_three_tries_when_no_start_gap_was_stretched);
    RUN_TEST(test_get_makes_two_more_tries_at_most_for_stretched_start_gaps);
    RUN_TEST(test_get_sends_once_when_a_stretched_frame_is_answered);
    RUN_TEST(test_get_asks_the_port_about_its_own_frame);
    RUN_TEST(test_set_asks_the_port_about_its_own_frame);
    RUN_TEST(test_an_acknowledged_command_gets_no_extra_try);
    RUN_TEST(test_set_sends_again_a_frame_whose_start_gap_was_stretched);
    RUN_TEST(test_set_makes_three_tries_when_no_start_gap_was_stretched);
    RUN_TEST(test_set_makes_two_more_tries_at_most_for_stretched_start_gaps);
    RUN_TEST(test_a_mute_module_gets_one_try_and_the_stretched_frames_again);
    RUN_TEST(test_a_command_is_never_sent_again);
    RUN_TEST(test_get_reuses_a_reply_younger_than_50_ms);
    RUN_TEST(test_get_asks_again_after_50_ms);
    RUN_TEST(test_get_keeps_registers_apart);
    RUN_TEST(test_get_keeps_services_and_devices_apart);
    RUN_TEST(test_restart_forgets_the_kept_replies);
    RUN_TEST(test_a_kept_reply_respects_the_capacity_of_the_caller);
    RUN_TEST(test_a_reply_longer_than_the_slot_is_not_kept);
    RUN_TEST(test_set_forgets_the_kept_reply);
    RUN_TEST(test_a_set_without_ack_forgets_the_kept_reply);
    RUN_TEST(test_a_full_table_drops_the_oldest_reply);
    RUN_TEST(test_attach_forgets_the_kept_replies);
    RUN_TEST(test_generations_skip_zero_at_the_wrap);
    RUN_TEST(test_kept_replies_stay_apart_when_generations_collide);
    RUN_TEST(test_a_stale_reply_is_dropped_when_seen);
    RUN_TEST(test_get_without_reply_is_not_kept);
    RUN_TEST(test_a_kept_reply_survives_a_plain_announce);
    RUN_TEST(test_a_kept_reply_is_served_while_the_device_is_mute);
    RUN_TEST(test_kept_replies_survive_the_wrap_of_millis);
    RUN_TEST(test_get_from_the_cache_sends_nothing_and_takes_no_time);
    RUN_TEST(test_a_reply_read_by_a_handler_during_a_set_is_forgotten);
    RUN_TEST(test_set_waits_for_ack_and_retries);
    RUN_TEST(test_set_gives_up_after_three_frames);
    RUN_TEST(test_command_is_sent_without_ack);
    RUN_TEST(test_event_counted_once);
    RUN_TEST(test_events_of_unsubscribed_devices_are_dropped);
    RUN_TEST(test_two_listeners_both_hear_an_event);
    RUN_TEST(test_unsubscribing_one_listener_leaves_the_other);
    RUN_TEST(test_the_same_listener_twice_hears_once);
    RUN_TEST(test_a_service_is_heard_by_a_bounded_number_of_listeners);
    RUN_TEST(test_poll_with_nothing_received_reads_once);
    RUN_TEST(test_same_announce_keeps_the_device);
    RUN_TEST(test_restart_gives_a_new_device);
    RUN_TEST(test_late_repeat_of_an_older_event_is_dropped);
    RUN_TEST(test_event_counter_wraps);
    RUN_TEST(test_a_restart_is_a_counter_that_does_not_climb);
    RUN_TEST(test_restart_forgets_the_event_counters);
    RUN_TEST(test_poll_from_isr_waits_while_busy);
    RUN_TEST(test_late_copy_after_a_restart_announce_is_dropped);
    RUN_TEST(test_the_last_copy_read_late_after_a_restart_is_no_new_event);
    RUN_TEST(test_copies_are_dropped_for_400_ms_after_the_event_heard);
    RUN_TEST(test_event_between_a_restart_and_its_announce_counts);
    RUN_TEST(test_copies_read_late_by_a_held_sketch_are_dropped);
    RUN_TEST(test_event_after_a_restart_counts_with_a_counter_given);
    RUN_TEST(test_same_counter_and_code_long_after_a_restart_counts);
    RUN_TEST(test_get_and_set_hold_the_bus);
    RUN_TEST(test_start_announces_the_board_as_a_client);
    RUN_TEST(test_keep_announcing_sends_only_what_is_due);
    RUN_TEST(test_client_announce_goes_on_while_the_sketch_waits);
    RUN_TEST(test_client_announce_waits_for_a_public_method_and_a_frame);
    RUN_TEST(test_client_announce_from_the_interrupt_keeps_1_ms_after_a_frame_of_the_board);
    RUN_TEST(test_client_announce_from_the_interrupt_goes_out_after_a_frame_of_a_module);
    RUN_TEST(test_a_frame_stays_1_ms_after_the_announce_from_the_interrupt);
    RUN_TEST(test_busy_sketch_announces_before_its_own_frame);
    RUN_TEST(test_no_client_announce_before_the_bus_is_used);
    RUN_TEST(test_a_restart_is_replayed_in_the_background_in_order);
    RUN_TEST(test_a_replayed_frame_whose_start_gap_was_stretched_goes_once_more);
    RUN_TEST(test_a_replayed_frame_goes_twice_at_most);
    RUN_TEST(test_the_tick_reads_the_line);
    RUN_TEST(test_one_frame_per_tick_the_announce_first);
    RUN_TEST(test_replay_waits_for_a_public_method_and_a_frame);
    RUN_TEST(test_nothing_is_replayed_during_a_get);
    RUN_TEST(test_a_get_right_after_a_replayed_frame_has_its_answer);
    RUN_TEST(test_replay_keeps_1_ms_after_a_frame_of_the_board);
    RUN_TEST(test_a_state_dropped_before_its_replay_sends_nothing);
    RUN_TEST(test_a_second_restart_within_2_s_is_replayed_2_s_after_the_replay);
    RUN_TEST(test_a_restart_in_the_middle_of_a_replay_starts_it_all_again);
    RUN_TEST(test_a_restart_before_a_late_replay_gets_the_whole_of_it);
    RUN_TEST(test_four_restarts_in_a_row_get_three_replays);
    RUN_TEST(test_restarts_during_the_replays_are_counted_too);
    RUN_TEST(test_a_write_of_the_sketch_starts_the_count_again);
    RUN_TEST(test_a_write_of_the_sketch_does_not_shorten_the_2_s);
    RUN_TEST(test_the_first_replayed_frame_waits_50_ms_after_the_announce);
    RUN_TEST(test_a_frame_of_the_sketch_stays_1_ms_after_a_replayed_frame);
    RUN_TEST(test_a_state_kept_after_the_restart_is_not_replayed);
    RUN_TEST(test_a_second_restart_that_announces_the_same_counter_is_replayed);
    RUN_TEST(test_replay_goes_to_the_same_device_and_service_only);
    RUN_TEST(test_a_service_that_changes_during_a_replay_gets_no_more_frame);
    RUN_TEST(test_a_module_plugged_back_is_replayed);
    RUN_TEST(test_a_module_gone_before_its_replay_gets_nothing);
    RUN_TEST(test_a_write_without_length_is_skipped);
    RUN_TEST(test_commands_and_several_services_are_replayed);
    RUN_TEST(test_one_state_per_service_the_last_one_kept);
    RUN_TEST(test_the_state_that_takes_a_service_keeps_its_2_s);
    RUN_TEST(test_a_state_not_written_by_the_sketch_is_written_in_the_background);
    RUN_TEST(test_a_write_again_does_not_hold_the_replay_of_a_restart);
    RUN_TEST(test_a_write_again_counts_in_the_replays_in_a_row);
    RUN_TEST(test_a_list_acknowledged_in_part_does_not_start_the_count_again);
    RUN_TEST(test_a_write_again_does_not_wait_for_the_2_s_of_a_replay);
    RUN_TEST(test_a_write_again_does_not_bring_a_held_replay_forward);
    RUN_TEST(test_a_write_again_in_the_middle_of_a_replay_gets_the_whole_list_soon);
    RUN_TEST(test_the_2_s_of_a_replay_hold_across_the_wrap_of_the_clock);
    RUN_TEST(test_a_state_not_written_after_a_restart_stays_due);
    RUN_TEST(test_states_never_written_by_the_sketch_are_replayed_three_times);
    RUN_TEST(test_the_state_of_a_service_can_be_dropped_by_its_place);
    RUN_TEST(test_a_state_moved_to_another_service_starts_afresh);
    RUN_TEST(test_attach_forgets_the_states);
    RUN_TEST(test_the_longest_write_fits_in_a_frame);
    RUN_TEST(test_a_brain_is_not_a_device);
    RUN_TEST(test_a_packet_longer_than_its_frame_is_dropped);
    RUN_TEST(test_an_announce_longer_than_its_frame_makes_no_device);
    RUN_TEST(test_a_frame_after_a_packet_longer_than_its_frame_is_heard);
    RUN_TEST(test_packets_before_one_longer_than_the_frame_are_delivered);
    RUN_TEST(test_get_is_not_satisfied_by_a_reply_longer_than_its_frame);
    RUN_TEST(test_a_packet_one_byte_longer_than_its_frame_is_dropped);
    RUN_TEST(test_the_last_packet_without_padding_is_delivered);
    RUN_TEST(test_a_packet_cut_in_its_header_is_dropped);
    RUN_TEST(test_every_packet_of_a_frame_is_delivered);
    RUN_TEST(test_zero_bytes_after_the_last_packet_change_nothing);
    RUN_TEST(test_a_frame_with_the_reserved_flag_changes_nothing);
    RUN_TEST(test_a_report_with_the_class_flag_changes_nothing);
    RUN_TEST(test_frames_with_these_flags_and_the_command_flag_change_nothing);
    RUN_TEST(test_a_frame_with_the_reserved_flag_is_skipped_whole);
    RUN_TEST(test_frames_without_these_flags_do_change_something);
    RUN_TEST(test_event_with_a_high_bit_in_its_service_index_is_heard);
    RUN_TEST(test_reply_with_a_high_bit_in_its_service_index_is_taken);
    RUN_TEST(test_ack_with_a_high_bit_in_its_service_index_is_taken);
    RUN_TEST(test_announce_with_a_high_bit_in_its_service_index_is_read);
    RUN_TEST(test_acks_and_the_control_service_keep_their_index);
    RUN_TEST(test_a_new_bus_is_all_zeros);
    RUN_TEST(test_messages_go_to_serial_by_default);
    RUN_TEST(test_the_logger_can_be_replaced_or_removed);
    RUN_TEST(test_a_get_in_a_handler_leaves_the_one_in_progress);
    RUN_TEST(test_a_set_in_a_handler_leaves_the_one_in_progress);
    RUN_TEST(test_a_set_in_a_handler_does_not_acknowledge_the_one_in_progress);
    return UNITY_END();
}
