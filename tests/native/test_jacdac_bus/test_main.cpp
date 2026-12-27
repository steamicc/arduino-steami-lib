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
    bus.unsubscribe(fake.id.data(), 1);
    line.emit(fake, 1, 0x01);
    bus.poll();
    TEST_ASSERT_EQUAL_UINT(0, seen.codes.size());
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
    delay(250);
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

static JacdacBus untouched;  // no test uses it

// Every sketch that includes STeaMi.h holds the bus: a value other than zero in it would keep a
// copy of the whole object, 2.7 KB, in the flash.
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

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_send_writes_the_packed_frame);
    RUN_TEST(test_send_waits_for_a_frame_being_received);
    RUN_TEST(test_a_frame_starts_1_ms_after_the_frame_sent_before);
    RUN_TEST(test_the_bus_remembers_the_end_of_its_own_frame);
    RUN_TEST(test_the_bus_looks_again_after_the_wait_of_1_ms);
    RUN_TEST(test_a_frame_goes_out_at_once_after_a_frame_of_a_module);
    RUN_TEST(test_a_frame_goes_out_at_once_on_a_line_at_rest);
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
    RUN_TEST(test_get_ignores_own_echo);
    RUN_TEST(test_get_times_out_within_budget);
    RUN_TEST(test_set_waits_for_ack_and_retries);
    RUN_TEST(test_set_gives_up_after_three_frames);
    RUN_TEST(test_command_is_sent_without_ack);
    RUN_TEST(test_event_counted_once);
    RUN_TEST(test_events_of_unsubscribed_devices_are_dropped);
    RUN_TEST(test_poll_with_nothing_received_reads_once);
    RUN_TEST(test_same_announce_keeps_the_device);
    RUN_TEST(test_restart_gives_a_new_device);
    RUN_TEST(test_late_repeat_of_an_older_event_is_dropped);
    RUN_TEST(test_event_counter_wraps);
    RUN_TEST(test_restart_forgets_the_event_counters);
    RUN_TEST(test_poll_from_isr_waits_while_busy);
    RUN_TEST(test_late_copy_after_a_restart_announce_is_dropped);
    RUN_TEST(test_same_counter_and_code_long_after_a_restart_counts);
    RUN_TEST(test_get_and_set_hold_the_bus);
    RUN_TEST(test_start_announces_the_board_as_a_client);
    RUN_TEST(test_client_announce_goes_on_while_the_sketch_waits);
    RUN_TEST(test_client_announce_waits_for_a_public_method_and_a_frame);
    RUN_TEST(test_client_announce_from_the_interrupt_keeps_1_ms_after_a_frame_of_the_board);
    RUN_TEST(test_client_announce_from_the_interrupt_goes_out_after_a_frame_of_a_module);
    RUN_TEST(test_a_frame_stays_1_ms_after_the_announce_from_the_interrupt);
    RUN_TEST(test_busy_sketch_announces_before_its_own_frame);
    RUN_TEST(test_no_client_announce_before_the_bus_is_used);
    RUN_TEST(test_a_brain_is_not_a_device);
    RUN_TEST(test_a_new_bus_is_all_zeros);
    RUN_TEST(test_messages_go_to_serial_by_default);
    RUN_TEST(test_the_logger_can_be_replaced_or_removed);
    return UNITY_END();
}
