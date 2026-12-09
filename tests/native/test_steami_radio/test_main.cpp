// SPDX-License-Identifier: GPL-3.0-or-later

// SteamiRadio over the host stand-in for STM32duinoBLE (tests/native/helpers/STM32duinoBLE.h),
// which refuses to advertise and scan at once like the BLE HCI Layer stack of the board. The
// frames and the rules are those of tests/test_steami_radio_mock.py of micropython-steami-lib
// v0.64.0, with the same vectors. advance() is loop() calling update() each millisecond.

#include <Arduino.h>
#include <STM32duinoBLE.h>
#include <Wire.h>
#include <string.h>
#include <unity.h>

#include <string>
#include <vector>

#include "SteamiBoard.h"
#include "SteamiRadio.h"
#include "SteamiTypes.h"

namespace {

using Bytes = std::vector<uint8_t>;

std::vector<std::string> lines;
void capture(const char* line) {
    lines.push_back(line);
}

constexpr const char* kE10 =
    "[STeaMi] SteamiRadio: the BLE radio of the STM32WB55 did not start. Install the BLE HCI "
    "Layer wireless stack: https://steamicc.github.io/steami-tools/"
    "webusb-wireless-stack/index.html (E10)";

// Unique ID of a V1c, its name with MicroPython: STeaMi-2C72 (MAC 02:07:53:e0:2c:72).
const uint8_t kUid[12] = {0x1c, 0x00, 0x2c, 0x00, 0x15, 0x50, 0x30, 0x4e, 0x43, 0x35, 0x37, 0x20};

const std::string OTHER = "c0:01:02:03:04:05";
const std::string THIRD = "c0:01:02:03:04:06";

uint8_t noJitter() {
    return 0;
}
uint8_t fullJitter() {
    return 127;
}

Bytes bytes(const char* s, size_t n) {
    return Bytes(reinterpret_cast<const uint8_t*>(s), reinterpret_cast<const uint8_t*>(s) + n);
}

Bytes text(const char* s) {
    return bytes(s, strlen(s));
}

Bytes int16le(int v) {
    return Bytes{static_cast<uint8_t>(v & 0xFF), static_cast<uint8_t>((v >> 8) & 0xFF)};
}

Bytes int8(int v) {
    return Bytes{static_cast<uint8_t>(v & 0xFF)};
}

/// trame_annonce() of the MicroPython scenarios of micropython-steami-sample.
Bytes scenarioFrame(const char* name, const Bytes& data) {
    Bytes out{static_cast<uint8_t>(strlen(name) + 1), 0x09};
    out.insert(out.end(), name, name + strlen(name));
    out.push_back(static_cast<uint8_t>(data.size() + 1));
    out.push_back(0xFF);
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

/// frame() of tests/fake_machine/bluetooth.py: optional flags, optional name, optional data.
Bytes frame(const char* name, const Bytes* data = nullptr, bool flags = false) {
    Bytes out;
    if (flags) {
        out.insert(out.end(), {0x02, 0x01, 0x06});
    }
    if (name != nullptr) {
        out.push_back(static_cast<uint8_t>(strlen(name) + 1));
        out.push_back(0x09);
        out.insert(out.end(), name, name + strlen(name));
    }
    if (data != nullptr) {
        out.push_back(static_cast<uint8_t>(data->size() + 1));
        out.push_back(0xFF);
        out.insert(out.end(), data->begin(), data->end());
    }
    return out;
}

void assertFrame(const Bytes& expected) {
    TEST_ASSERT_TRUE(BLE.advertising);
    TEST_ASSERT_EQUAL(expected.size(), BLE.frame.size());
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected.data(), BLE.frame.data(), expected.size());
}

/// loop() calling update() each millisecond for `ms` milliseconds.
void advance(SteamiRadio& radio, uint32_t ms) {
    for (uint32_t k = 0; k < ms; k++) {
        millisClock() += 1;
        radio.update();
    }
}

int advertiseStarts() {
    return BLE.count("advertise");
}

std::vector<std::string> list(SteamiRadio& radio, const char* prefix = "") {
    String out[SteamiRadio::MAX_DEVICES];
    const int n = radio.devices(out, SteamiRadio::MAX_DEVICES, prefix);
    std::vector<std::string> names;
    for (int i = 0; i < n; i++) {
        names.emplace_back(out[i].c_str());
    }
    return names;
}

bool contains(const std::vector<std::string>& names, const char* name) {
    for (const std::string& n : names) {
        if (n == name) {
            return true;
        }
    }
    return false;
}

SteamiBoard board(Wire, SteamiBoardPins::steami());

}  // namespace

void setUp(void) {
    BLE.reset();
    SteamiRadio::resetForTests();
    SteamiRadio::jitterForTests = noJitter;
    memcpy(SteamiRadio::uidForTests, kUid, sizeof(kUid));
    millisClock() = 1000;
    clockHook() = nullptr;
    lines.clear();
    board.setLogger(capture);
}

void tearDown(void) {
    clockHook() = nullptr;
}

// --------------------------------------------------
// Start
// --------------------------------------------------

void test_creating_touches_no_hardware(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_EQUAL(static_cast<int>(SteamiStatus::NOT_STARTED),
                      static_cast<int>(radio.status()));
    TEST_ASSERT_EQUAL_STRING("not started", radio.error());
    TEST_ASSERT_EQUAL(0, (int)list(radio).size());
    TEST_ASSERT_FALSE(radio.heard("STeaMi-S"));
    TEST_ASSERT_EQUAL(0, radio.rssi("STeaMi-S"));
    TEST_ASSERT_EQUAL(0, radio.value("STeaMi-S"));
    TEST_ASSERT_FALSE(radio.received("STeaMi-S"));
    radio.update();
    TEST_ASSERT_EQUAL(0, BLE.beginCalls);
    TEST_ASSERT_NULL(BLE.handler);
}

void test_begin_starts_the_radio_once(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_TRUE(radio.begin());
    TEST_ASSERT_TRUE(BLE.started);
    TEST_ASSERT_NOT_NULL(BLE.handler);
    TEST_ASSERT_TRUE(radio.isAvailable());
    TEST_ASSERT_EQUAL_STRING("", radio.error());
    TEST_ASSERT_EQUAL_STRING("STM32WB55", radio.chip());
    TEST_ASSERT_TRUE(radio.begin());
    TEST_ASSERT_EQUAL(1, BLE.beginCalls);
    TEST_ASSERT_EQUAL(0, (int)BLE.calls.size());
    TEST_ASSERT_EQUAL(0, (int)lines.size());
}

void test_begin_without_the_wireless_stack_reports_e10_once(void) {
    SteamiBoard local(Wire, SteamiBoardPins::steami());
    local.setLogger(capture);
    BLE.failBegin = true;
    SteamiRadio radio(local);
    TEST_ASSERT_FALSE(radio.begin());
    TEST_ASSERT_EQUAL(static_cast<int>(SteamiStatus::NOT_RESPONDING),
                      static_cast<int>(radio.status()));
    TEST_ASSERT_EQUAL_STRING("no answer", radio.error());
    TEST_ASSERT_EQUAL_STRING("", radio.chip());
    TEST_ASSERT_EQUAL(1, (int)lines.size());
    TEST_ASSERT_EQUAL_STRING(kE10, lines[0].c_str());
    // Every other call does nothing.
    TEST_ASSERT_FALSE(radio.advertise("STeaMi-S", 12));
    radio.listen();
    TEST_ASSERT_EQUAL(0, radio.scan(100));
    TEST_ASSERT_EQUAL_STRING("", radio.name().c_str());
    radio.setInterval(200);
    radio.stopAdvertising();
    radio.end();
    TEST_ASSERT_EQUAL(0, (int)BLE.calls.size());
    TEST_ASSERT_FALSE(radio.begin());
    TEST_ASSERT_EQUAL(1, BLE.beginCalls);
    TEST_ASSERT_EQUAL(1, (int)lines.size());
}

void test_name_comes_from_the_unique_id_as_in_micropython(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_EQUAL_STRING("STeaMi-2C72", radio.name().c_str());
    TEST_ASSERT_TRUE(BLE.started);
    char name[12];
    steami_radio::nameFromUid(kUid, name, sizeof(name));
    TEST_ASSERT_EQUAL_STRING("STeaMi-2C72", name);
    // u[0] << 2 keeps its low byte: 0xFF gives 0xFE.
    const uint8_t high[12] = {0xFF, 0, 0x0A};
    steami_radio::nameFromUid(high, name, sizeof(name));
    TEST_ASSERT_EQUAL_STRING("STeaMi-0AFE", name);
}

void test_name_does_not_follow_the_random_address(void) {
    // STM32duinoBLE draws a random static address at each start: the name stays.
    BLE.mac = "d1:22:33:44:ce:d3";
    SteamiRadio radio(board);
    TEST_ASSERT_EQUAL_STRING("STeaMi-2C72", radio.name().c_str());
}

// --------------------------------------------------
// Frames
// --------------------------------------------------

void test_int16_frame_is_the_scenario_frame(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_TRUE(radio.advertise("STeaMi-S", 287));
    assertFrame(scenarioFrame("STeaMi-S", int16le(287)));
    assertFrame(bytes("\x09\x09STeaMi-S\x03\xff\x1f\x01", 14));
    radio.advertise("STeaMi-S", -1);
    assertFrame(scenarioFrame("STeaMi-S", int16le(-1)));
    radio.advertise("STeaMi-S", -32768);
    assertFrame(scenarioFrame("STeaMi-S", int16le(-32768)));
    radio.advertise("STeaMi-S", 32767);
    assertFrame(scenarioFrame("STeaMi-S", int16le(32767)));
}

void test_int8_frame_is_the_relay_frame(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_TRUE(radio.advertise("STeaMi-R", 1, 1));
    assertFrame(scenarioFrame("STeaMi-R", int8(1)));
    assertFrame(bytes("\x09\x09STeaMi-R\x02\xff\x01", 13));
    radio.advertise("STeaMi-R", -128, 1);
    assertFrame(scenarioFrame("STeaMi-R", int8(-128)));
}

void test_frame_without_value_is_the_name_alone(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_TRUE(radio.advertise("Beacon_M1"));
    assertFrame(
        bytes("\x0a\x09"
              "Beacon_M1",
              11));
    TEST_ASSERT_TRUE(radio.advertise());
    assertFrame(text("\x0c\x09STeaMi-2C72"));
}

void test_default_name_is_name(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_TRUE(radio.advertise(2137));
    assertFrame(scenarioFrame("STeaMi-2C72", int16le(2137)));
    TEST_ASSERT_TRUE(radio.advertise(radio.name(), 5));
    assertFrame(scenarioFrame("STeaMi-2C72", int16le(5)));
}

void test_float_value_is_rounded(void) {
    SteamiRadio radio(board);
    radio.advertise("T", 2136.6);
    assertFrame(scenarioFrame("T", int16le(2137)));
    radio.advertise("T", -0.6f, 1);
    assertFrame(scenarioFrame("T", int8(-1)));
}

void test_text_frame_has_the_stx_marker(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_TRUE(radio.advertise("STeaMi-A", "hello"));
    assertFrame(bytes("\x09\x09STeaMi-A\x07\xff\x02hello", 18));
    radio.advertise("STeaMi-A", "\xc3\xa9t\xc3\xa9");  // "été"
    assertFrame(scenarioFrame("STeaMi-A", text("\x02\xc3\xa9t\xc3\xa9")));
    radio.advertise(String("STeaMi-A"), String("abc"));
    assertFrame(scenarioFrame("STeaMi-A", text("\x02"
                                               "abc")));
}

void test_short_text_is_padded_to_three_bytes(void) {
    // One and two bytes are the integer frames: a text never has that length.
    SteamiRadio radio(board);
    radio.advertise("A", "");
    assertFrame(
        bytes("\x02\x09"
              "A\x04\xff\x02\x00\x00",
              8));
    radio.advertise("A", "x");
    assertFrame(
        bytes("\x02\x09"
              "A\x04\xff\x02x\x00",
              8));
    radio.advertise("A", "xy");
    assertFrame(
        bytes("\x02\x09"
              "A\x04\xff\x02xy",
              8));
}

void test_longest_text_fills_31_bytes(void) {
    SteamiRadio radio(board);
    const String name = radio.name();
    TEST_ASSERT_EQUAL(11, (int)name.length());
    TEST_ASSERT_TRUE(radio.advertise(name, String(std::string(15, 'x'))));  // 26 - 11
    TEST_ASSERT_EQUAL(31, (int)BLE.frame.size());
    TEST_ASSERT_FALSE(radio.advertise(name, String(std::string(16, 'x'))));
    std::string eight;
    for (int i = 0; i < 8; i++) {
        eight += "\xc3\xa9";  // 16 bytes of UTF-8
    }
    TEST_ASSERT_FALSE(radio.advertise(name, String(eight)));
    TEST_ASSERT_EQUAL(31, (int)BLE.frame.size());
}

void test_too_long_name_is_refused(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_TRUE(radio.advertise(std::string(25, 'n').c_str(), 1));
    TEST_ASSERT_EQUAL(31, (int)BLE.frame.size());
    TEST_ASSERT_FALSE(radio.advertise(std::string(26, 'n').c_str(), 1));
    TEST_ASSERT_TRUE(radio.advertise(std::string(29, 'n').c_str()));
    TEST_ASSERT_FALSE(radio.advertise(std::string(30, 'n').c_str()));
}

void test_value_out_of_range_is_refused(void) {
    const long values[] = {32768, -32769, 128, -129, 1, 1};
    const uint8_t sizes[] = {2, 2, 1, 1, 3, 0};
    for (int i = 0; i < 6; i++) {
        BLE.reset();
        SteamiRadio::resetForTests();
        SteamiRadio radio(board);
        TEST_ASSERT_FALSE(radio.advertise("A", values[i], sizes[i]));
        TEST_ASSERT_FALSE(BLE.advertising);
    }
}

// --------------------------------------------------
// Advertising alone
// --------------------------------------------------

void test_advertising_alone_is_continuous_and_non_connectable(void) {
    SteamiRadio radio(board);
    radio.advertise("STeaMi-S", 5);
    assertFrame(scenarioFrame("STeaMi-S", Bytes{0x05, 0x00}));
    TEST_ASSERT_FALSE(BLE.advertisedConnectable);
    TEST_ASSERT_EQUAL(160, BLE.advertisedUnits);  // 100 ms in 0.625 ms steps
    advance(radio, 5000);
    TEST_ASSERT_FALSE(BLE.scanning);
    TEST_ASSERT_EQUAL(1, advertiseStarts());
    TEST_ASSERT_EQUAL(0, BLE.count("scan"));
}

void test_same_frame_does_not_restart_the_advertisement(void) {
    SteamiRadio radio(board);
    radio.advertise("STeaMi-S", 5);
    radio.advertise("STeaMi-S", 5);
    TEST_ASSERT_EQUAL(1, advertiseStarts());
    radio.advertise("STeaMi-S", 6);
    TEST_ASSERT_EQUAL(2, advertiseStarts());
    assertFrame(scenarioFrame("STeaMi-S", Bytes{0x06, 0x00}));
}

void test_set_interval_changes_the_running_advertisement(void) {
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    TEST_ASSERT_TRUE(radio.setInterval(1000));
    TEST_ASSERT_EQUAL(1600, BLE.advertisedUnits);
    radio.setInterval(100);
    TEST_ASSERT_EQUAL(160, BLE.advertisedUnits);
    TEST_ASSERT_FALSE(radio.setInterval(19));
    TEST_ASSERT_FALSE(radio.setInterval(10241));
    TEST_ASSERT_EQUAL(160, BLE.advertisedUnits);
}

void test_set_interval_before_advertising(void) {
    SteamiRadio radio(board);
    radio.setInterval(250);
    TEST_ASSERT_EQUAL(0, (int)BLE.calls.size());
    radio.advertise("A", 1);
    TEST_ASSERT_EQUAL(400, BLE.advertisedUnits);
}

void test_stop_advertising(void) {
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    radio.stopAdvertising();
    TEST_ASSERT_FALSE(BLE.advertising);
    radio.stopAdvertising();
    advance(radio, 1000);
    TEST_ASSERT_FALSE(BLE.scanning);
    TEST_ASSERT_FALSE(BLE.advertising);
}

// --------------------------------------------------
// Listening alone
// --------------------------------------------------

void test_listening_alone_chains_active_scans(void) {
    SteamiRadio radio(board);
    radio.listen();
    TEST_ASSERT_TRUE(BLE.scanning);
    TEST_ASSERT_TRUE(BLE.duplicates);  // every frame, not the first one only
    advance(radio, 300);
    TEST_ASSERT_TRUE(BLE.scanning);
    TEST_ASSERT_EQUAL(2, BLE.count("scan"));
    advance(radio, 3000);
    TEST_ASSERT_FALSE(BLE.advertising);
    TEST_ASSERT_EQUAL(0, BLE.refused);
}

void test_listen_false_stops_at_the_end_of_the_scan(void) {
    SteamiRadio radio(board);
    radio.listen();
    advance(radio, 100);
    radio.listen(false);
    TEST_ASSERT_TRUE(BLE.scanning);
    advance(radio, 200);
    TEST_ASSERT_FALSE(BLE.scanning);
    advance(radio, 1000);
    TEST_ASSERT_EQUAL(1, BLE.count("scan"));
}

void test_listening_phase_gets_a_random_jitter(void) {
    SteamiRadio::jitterForTests = fullJitter;
    SteamiRadio radio(board);
    radio.listen();
    advance(radio, 426);
    TEST_ASSERT_EQUAL(1, BLE.count("scan"));
    advance(radio, 1);
    TEST_ASSERT_EQUAL(2, BLE.count("scan"));
}

void test_jitter_of_the_board_stays_below_128_ms(void) {
    SteamiRadio::jitterForTests = nullptr;
    SteamiRadio radio(board);
    radio.listen();
    uint32_t last = millisClock();
    int scans = BLE.count("scan");
    for (int k = 0; k < 2000; k++) {
        advance(radio, 1);
        if (BLE.count("scan") != scans) {
            const uint32_t phase = millisClock() - last;
            TEST_ASSERT_TRUE(phase >= 300 && phase <= 427);
            scans = BLE.count("scan");
            last = millisClock();
        }
    }
    TEST_ASSERT_TRUE(scans >= 5);
}

// --------------------------------------------------
// Alternation
// --------------------------------------------------

void test_alternates_advertising_and_listening(void) {
    SteamiRadio radio(board);
    radio.listen();
    radio.advertise("STeaMi-S", 7);
    // The running scan ends first: the stack refuses to advertise during a scan.
    TEST_ASSERT_FALSE(BLE.advertising);
    advance(radio, 300);
    assertFrame(scenarioFrame("STeaMi-S", Bytes{0x07, 0x00}));
    advance(radio, 299);
    TEST_ASSERT_TRUE(BLE.advertising);
    advance(radio, 1);
    TEST_ASSERT_FALSE(BLE.advertising);
    TEST_ASSERT_TRUE(BLE.scanning);
    advance(radio, 300);
    TEST_ASSERT_TRUE(BLE.advertising);
    for (int i = 0; i < 20; i++) {
        advance(radio, 600);
    }
    TEST_ASSERT_EQUAL(0, BLE.refused);
    TEST_ASSERT_EQUAL(22, advertiseStarts());
}

void test_advertising_phase_lasts_at_least_the_interval(void) {
    SteamiRadio radio(board);
    radio.setInterval(1000);
    radio.advertise("A", 1);
    radio.listen();
    advance(radio, 999);
    TEST_ASSERT_TRUE(BLE.advertising);
    advance(radio, 1);
    TEST_ASSERT_TRUE(BLE.scanning);
}

void test_new_value_during_a_scan_waits_for_the_next_advertising_phase(void) {
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    radio.listen();
    advance(radio, 300);
    TEST_ASSERT_TRUE(BLE.scanning);
    const size_t calls = BLE.calls.size();
    radio.advertise("A", 2);
    TEST_ASSERT_EQUAL(calls, BLE.calls.size());
    advance(radio, 300);
    assertFrame(scenarioFrame("A", Bytes{0x02, 0x00}));
    TEST_ASSERT_EQUAL(0, BLE.refused);
}

void test_new_value_during_advertising_phase_is_sent_at_once(void) {
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    radio.listen();
    advance(radio, 100);
    radio.advertise("A", 2);
    assertFrame(scenarioFrame("A", Bytes{0x02, 0x00}));
    // The phase keeps its length.
    advance(radio, 200);
    TEST_ASSERT_TRUE(BLE.scanning);
}

void test_stop_advertising_during_alternation_keeps_listening(void) {
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    radio.listen();
    advance(radio, 100);
    radio.stopAdvertising();
    TEST_ASSERT_FALSE(BLE.advertising);
    TEST_ASSERT_TRUE(BLE.scanning);
    for (int i = 0; i < 5; i++) {
        advance(radio, 300);
        TEST_ASSERT_TRUE(BLE.scanning);
    }
    TEST_ASSERT_EQUAL(0, BLE.refused);
}

void test_listen_false_during_alternation_goes_back_to_continuous_advertising(void) {
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    radio.listen();
    advance(radio, 100);
    radio.listen(false);
    advance(radio, 5000);
    TEST_ASSERT_TRUE(BLE.advertising);
    TEST_ASSERT_FALSE(BLE.scanning);
    radio.listen();
    radio.listen(false);
    radio.listen();
    advance(radio, 300);
    TEST_ASSERT_TRUE(BLE.scanning);
}

void test_listen_while_advertising_starts_the_alternation(void) {
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    advance(radio, 1000);
    radio.listen();
    TEST_ASSERT_TRUE(BLE.advertising);
    advance(radio, 300);
    TEST_ASSERT_TRUE(BLE.scanning);
    TEST_ASSERT_EQUAL(0, BLE.refused);
}

void test_refused_start_is_tried_again(void) {
    SteamiRadio radio(board);
    BLE.failNext = true;
    radio.advertise("A", 1);
    TEST_ASSERT_FALSE(BLE.advertising);
    advance(radio, 50);
    TEST_ASSERT_TRUE(BLE.advertising);
    radio.listen();
    advance(radio, 300);
    TEST_ASSERT_TRUE(BLE.scanning);
    BLE.failNext = true;
    advance(radio, 300);  // the scan ends; the next advertisement fails, then works
    TEST_ASSERT_FALSE(BLE.advertising);
    advance(radio, 50);
    TEST_ASSERT_TRUE(BLE.advertising);
}

void test_refused_scan_is_tried_again(void) {
    SteamiRadio radio(board);
    BLE.failNext = true;
    radio.listen();
    TEST_ASSERT_FALSE(BLE.scanning);  // stopScan() after the refusal
    advance(radio, 50);
    TEST_ASSERT_TRUE(BLE.scanning);
}

// --------------------------------------------------
// Reception
// --------------------------------------------------

void test_received_value_and_rssi(void) {
    SteamiRadio radio(board);
    radio.listen();
    TEST_ASSERT_TRUE(BLE.hear(OTHER, -60, scenarioFrame("STeaMi-S", int16le(287))));
    TEST_ASSERT_TRUE(radio.hasValue("STeaMi-S"));
    TEST_ASSERT_EQUAL(287, radio.value("STeaMi-S"));
    TEST_ASSERT_EQUAL(-60, radio.rssi("STeaMi-S"));
    TEST_ASSERT_TRUE(radio.heard("STeaMi-S"));
    TEST_ASSERT_FALSE(radio.hasText("STeaMi-S"));
    TEST_ASSERT_TRUE(radio.received("STeaMi-S"));
    TEST_ASSERT_FALSE(radio.received("STeaMi-S"));
    TEST_ASSERT_FALSE(radio.received("STeaMi-R"));
    BLE.hear(OTHER, -61, scenarioFrame("STeaMi-S", int16le(-1)));
    TEST_ASSERT_TRUE(radio.received(String("STeaMi-S")));
    TEST_ASSERT_EQUAL(-1, radio.value(String("STeaMi-S")));
}

void test_received_int8_and_text_values(void) {
    SteamiRadio radio(board);
    radio.listen();
    BLE.hear(OTHER, -60, scenarioFrame("STeaMi-R", int8(-5)));
    TEST_ASSERT_EQUAL(-5, radio.value("STeaMi-R"));
    BLE.hear(THIRD, -60, scenarioFrame("STeaMi-A", text("\x02\xc3\xa9t\xc3\xa9")));
    TEST_ASSERT_TRUE(radio.hasText("STeaMi-A"));
    TEST_ASSERT_FALSE(radio.hasValue("STeaMi-A"));
    TEST_ASSERT_EQUAL(0, radio.value("STeaMi-A"));
    TEST_ASSERT_EQUAL_STRING("\xc3\xa9t\xc3\xa9", radio.text("STeaMi-A").c_str());
    BLE.hear(THIRD, -60, scenarioFrame("STeaMi-A", bytes("\x02x\x00", 3)));
    TEST_ASSERT_EQUAL_STRING("x", radio.text("STeaMi-A").c_str());
    BLE.hear(THIRD, -60, scenarioFrame("STeaMi-A", bytes("\x02\x00\x00", 3)));
    TEST_ASSERT_TRUE(radio.hasText("STeaMi-A"));
    TEST_ASSERT_EQUAL_STRING("", radio.text("STeaMi-A").c_str());
}

void test_text_sent_is_the_text_received(void) {
    SteamiRadio sender(board);
    sender.advertise("STeaMi-A", "bonjour");
    const Bytes sent = BLE.frame;
    sender.stopAdvertising();
    sender.end();
    SteamiRadio receiver(board);
    receiver.listen();
    BLE.hear(OTHER, -50, sent);
    TEST_ASSERT_EQUAL_STRING("bonjour", receiver.text("STeaMi-A").c_str());
}

void test_other_manufacturer_data_reads_none(void) {
    const Bytes vectors[] = {
        bytes("\xff\xff\x59\x08", 4),  // ble-beacon: company 0xFFFF, then an int16
        bytes("\x4c\x00\x10\x05", 4),  // a phone: Apple company ID
        bytes("\x02\xff\xfe", 3),      // the text marker with bytes that are not UTF-8
        Bytes{},
    };
    for (const Bytes& data : vectors) {
        BLE.reset();
        SteamiRadio::resetForTests();
        SteamiRadio radio(board);
        radio.listen();
        BLE.hear(OTHER, -60, scenarioFrame("X", data));
        TEST_ASSERT_FALSE(radio.hasValue("X"));
        TEST_ASSERT_FALSE(radio.hasText("X"));
        TEST_ASSERT_EQUAL(0, radio.value("X"));
        TEST_ASSERT_EQUAL_STRING("", radio.text("X").c_str());
        TEST_ASSERT_EQUAL(-60, radio.rssi("X"));
    }
}

void test_first_manufacturer_data_counts(void) {
    // As extract_manufacturer_data() of the scenarios and their Arduino sketches.
    SteamiRadio radio(board);
    radio.listen();
    const Bytes seven{0x07};
    Bytes adv = frame("X", &seven);
    adv.insert(adv.end(), {0x02, 0xFF, 0x09});
    BLE.hear(OTHER, -60, adv);
    TEST_ASSERT_EQUAL(7, radio.value("X"));
}

void test_frame_without_manufacturer_data_reads_none(void) {
    SteamiRadio radio(board);
    radio.listen();
    BLE.hear(OTHER, -60, frame("Beacon_M1", nullptr, true));
    TEST_ASSERT_FALSE(radio.hasValue("Beacon_M1"));
    TEST_ASSERT_EQUAL(-60, radio.rssi("Beacon_M1"));
    TEST_ASSERT_TRUE(radio.received("Beacon_M1"));
}

void test_a_device_is_also_found_by_its_address(void) {
    SteamiRadio radio(board);
    radio.listen();
    BLE.hear(OTHER, -60, scenarioFrame("STeaMi-S", Bytes{0x01, 0x02}));
    TEST_ASSERT_EQUAL(1, (int)list(radio).size());
    TEST_ASSERT_EQUAL_STRING("STeaMi-S", list(radio)[0].c_str());
    TEST_ASSERT_EQUAL(0x0201, radio.value("STeaMi-S"));
    TEST_ASSERT_EQUAL(0x0201, radio.value("c0:01:02:03:04:05"));
}

void test_devices_strongest_first_with_prefix(void) {
    SteamiRadio radio(board);
    radio.listen();
    const Bytes one{0x01, 0x00};
    const Bytes two{0x02, 0x00};
    const Bytes apple{0x4c, 0x00};
    BLE.hear(OTHER, -80, frame("STeaMi-1234", &one));
    BLE.hear(THIRD, -40, frame("STeaMi-ABCD", &two));
    BLE.hear("11:11:11:11:11:11", -60, frame(nullptr, &apple));
    BLE.hear("22:22:22:22:22:22", -50, frame("Phone"));
    const std::vector<std::string> all = list(radio);
    TEST_ASSERT_EQUAL(4, (int)all.size());
    TEST_ASSERT_EQUAL_STRING("STeaMi-ABCD", all[0].c_str());
    TEST_ASSERT_EQUAL_STRING("Phone", all[1].c_str());
    TEST_ASSERT_EQUAL_STRING("11:11:11:11:11:11", all[2].c_str());
    TEST_ASSERT_EQUAL_STRING("STeaMi-1234", all[3].c_str());
    const std::vector<std::string> steami = list(radio, "STeaMi");
    TEST_ASSERT_EQUAL(2, (int)steami.size());
    TEST_ASSERT_EQUAL_STRING("STeaMi-ABCD", steami[0].c_str());
    TEST_ASSERT_EQUAL_STRING("STeaMi-1234", steami[1].c_str());
    TEST_ASSERT_EQUAL(0, (int)list(radio, "Nothing").size());
    TEST_ASSERT_EQUAL(-60, radio.rssi("11:11:11:11:11:11"));
    // max bounds what is written.
    String two_names[2];
    TEST_ASSERT_EQUAL(2, radio.devices(two_names, 2));
    TEST_ASSERT_EQUAL_STRING("Phone", two_names[1].c_str());
}

void test_own_frames_are_not_listed(void) {
    SteamiRadio radio(board);
    radio.listen();
    const Bytes one{0x01, 0x00};
    BLE.hear(BLE.mac, -20, frame("STeaMi-2C72", &one));
    TEST_ASSERT_EQUAL(0, (int)list(radio).size());
    TEST_ASSERT_FALSE(radio.received("STeaMi-2C72"));
}

void test_later_frame_keeps_the_name_and_reads_its_own_value(void) {
    // STM32duinoBLE joins a scan response to its advertisement: the name and the value of a
    // scannable device come in one report. A later frame without a name keeps the name.
    SteamiRadio radio(board);
    radio.listen();
    const Bytes five{0x05, 0x00};
    BLE.hear(OTHER, -70, frame(nullptr, &five));
    TEST_ASSERT_EQUAL_STRING("c0:01:02:03:04:05", list(radio)[0].c_str());
    Bytes joined = frame(nullptr, &five);
    const Bytes name = frame("Sensor");
    joined.insert(joined.end(), name.begin(), name.end());
    BLE.hear(OTHER, -71, joined);
    TEST_ASSERT_EQUAL_STRING("Sensor", list(radio)[0].c_str());
    TEST_ASSERT_EQUAL(5, radio.value("Sensor"));
    TEST_ASSERT_EQUAL(-71, radio.rssi("Sensor"));
    // A new advertisement without the value clears it; the name stays.
    BLE.hear(OTHER, -72, frame(nullptr));
    TEST_ASSERT_FALSE(radio.hasValue("Sensor"));
    TEST_ASSERT_TRUE(radio.heard("Sensor"));
}

void test_two_boards_with_one_name_read_the_last_heard(void) {
    SteamiRadio radio(board);
    radio.listen();
    const Bytes one{0x01, 0x00};
    const Bytes two{0x02, 0x00};
    BLE.hear(OTHER, -70, frame("STeaMi-S", &one));
    radio.update();
    advance(radio, 1);
    BLE.hear(THIRD, -50, frame("STeaMi-S", &two));
    TEST_ASSERT_EQUAL(2, radio.value("STeaMi-S"));
    TEST_ASSERT_EQUAL(-50, radio.rssi("STeaMi-S"));
    TEST_ASSERT_TRUE(radio.received("STeaMi-S"));
    TEST_ASSERT_FALSE(radio.received("STeaMi-S"));
}

void test_silent_board_ages_out(void) {
    SteamiRadio radio(board);
    radio.listen();
    const Bytes one{0x01, 0x00};
    BLE.hear(OTHER, -60, frame("STeaMi-S", &one));
    radio.update();
    radio.listen(false);
    advance(radio, 3000);
    TEST_ASSERT_EQUAL(-60, radio.rssi("STeaMi-S"));
    TEST_ASSERT_EQUAL(1, radio.value("STeaMi-S"));
    TEST_ASSERT_EQUAL(1, (int)list(radio).size());
    advance(radio, 1);
    TEST_ASSERT_FALSE(radio.heard("STeaMi-S"));
    TEST_ASSERT_EQUAL(0, radio.rssi("STeaMi-S"));
    TEST_ASSERT_FALSE(radio.hasValue("STeaMi-S"));
    TEST_ASSERT_EQUAL(0, (int)list(radio).size());
    radio.setMaxAge(10000);
    TEST_ASSERT_EQUAL(-60, radio.rssi("STeaMi-S"));
}

void test_table_keeps_16_devices_dropping_unnamed_ones_first(void) {
    SteamiRadio radio(board);
    radio.listen(true);
    const Bytes one{0x01, 0x00};
    char address[18];
    BLE.hear("00:00:00:00:00:00", -60, frame("STeaMi-old", &one));
    advance(radio, 1);
    for (int i = 1; i < 15; i++) {
        snprintf(address, sizeof(address), "%02x:%02x:%02x:%02x:%02x:%02x", i, i, i, i, i, i);
        char name[8];
        snprintf(name, sizeof(name), "N%d", i);
        BLE.hear(address, -60, frame(name));
        advance(radio, 1);
    }
    BLE.hear("0f:0f:0f:0f:0f:0f", -60, frame(nullptr));  // the only unnamed one
    advance(radio, 1);
    TEST_ASSERT_EQUAL(16, (int)list(radio).size());
    BLE.hear("10:10:10:10:10:10", -60, frame("New"));
    std::vector<std::string> names = list(radio);
    TEST_ASSERT_EQUAL(16, (int)names.size());
    TEST_ASSERT_FALSE(contains(names, "0f:0f:0f:0f:0f:0f"));
    TEST_ASSERT_TRUE(contains(names, "STeaMi-old"));
    advance(radio, 1);
    BLE.hear("11:11:11:11:11:11", -60, frame("Newer"));
    names = list(radio);
    TEST_ASSERT_FALSE(contains(names, "STeaMi-old"));
    TEST_ASSERT_TRUE(contains(names, "Newer"));
}

// --------------------------------------------------
// Blocking scan
// --------------------------------------------------

void test_scan_blocks_for_the_duration_and_counts(void) {
    SteamiRadio radio(board);
    const uint32_t start = millisClock();
    std::vector<bool> heard;
    clockHook() = [&]() {
        const Bytes one{0x01, 0x00};
        if (millisClock() == start + 1000) {
            heard.push_back(BLE.hear(OTHER, -60, frame("STeaMi-1", &one)));
        }
        if (millisClock() == start + 4000) {
            heard.push_back(BLE.hear(THIRD, -50, frame(nullptr)));
        }
    };
    TEST_ASSERT_EQUAL(2, radio.scan(5000));
    clockHook() = nullptr;
    TEST_ASSERT_EQUAL(2, (int)heard.size());
    TEST_ASSERT_TRUE(heard[0] && heard[1]);
    TEST_ASSERT_TRUE(millisClock() - start >= 5000 && millisClock() - start < 5100);
    TEST_ASSERT_FALSE(BLE.scanning);
    // Heard during the scan: fresh at its end, even after max_age.
    std::vector<std::string> names = list(radio);
    TEST_ASSERT_EQUAL(2, (int)names.size());
    TEST_ASSERT_EQUAL_STRING("c0:01:02:03:04:06", names[0].c_str());
    TEST_ASSERT_EQUAL_STRING("STeaMi-1", names[1].c_str());
    advance(radio, 3000);
    TEST_ASSERT_EQUAL(2, (int)list(radio).size());
}

void test_scan_empties_the_table_first(void) {
    SteamiRadio radio(board);
    radio.listen();
    BLE.hear(OTHER, -60, frame("Old"));
    radio.update();
    TEST_ASSERT_EQUAL(1, (int)list(radio).size());
    TEST_ASSERT_EQUAL(0, radio.scan(100));
    TEST_ASSERT_EQUAL(0, (int)list(radio).size());
}

void test_scan_during_alternation_then_resumes(void) {
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    radio.listen();
    advance(radio, 100);  // advertising phase
    TEST_ASSERT_EQUAL(0, radio.scan(200));
    TEST_ASSERT_EQUAL(0, BLE.refused);
    TEST_ASSERT_TRUE(BLE.advertising);  // resumed
    advance(radio, 300);
    TEST_ASSERT_TRUE(BLE.scanning);  // the alternation goes on
    advance(radio, 100);             // listening phase
    TEST_ASSERT_EQUAL(0, radio.scan(200));
    TEST_ASSERT_EQUAL(0, BLE.refused);
    advance(radio, 3000);
    TEST_ASSERT_EQUAL(0, BLE.refused);
}

void test_scan_of_zero_ms_does_nothing(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_EQUAL(0, radio.scan(0));
    TEST_ASSERT_EQUAL(0, (int)BLE.calls.size());
}

void test_scan_after_stop_leaves_the_radio_quiet(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_EQUAL(0, radio.scan(100));
    advance(radio, 1000);
    TEST_ASSERT_FALSE(BLE.scanning);
    TEST_ASSERT_FALSE(BLE.advertising);
}

// --------------------------------------------------
// End
// --------------------------------------------------

void test_end_stops_everything_and_frees_the_handler(void) {
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    radio.listen();
    advance(radio, 400);
    BLE.hear(OTHER, -60, frame("B"));
    radio.update();
    radio.end();
    TEST_ASSERT_FALSE(BLE.advertising);
    TEST_ASSERT_FALSE(BLE.scanning);
    TEST_ASSERT_NULL(BLE.handler);
    TEST_ASSERT_EQUAL(static_cast<int>(SteamiStatus::NOT_STARTED),
                      static_cast<int>(radio.status()));
    TEST_ASSERT_EQUAL(0, (int)list(radio).size());
    advance(radio, 2000);
    TEST_ASSERT_FALSE(BLE.advertising);
    TEST_ASSERT_FALSE(BLE.scanning);
    radio.listen();
    TEST_ASSERT_TRUE(BLE.scanning);
    TEST_ASSERT_NOT_NULL(BLE.handler);
    TEST_ASSERT_EQUAL(1, BLE.beginCalls);  // the radio stayed started
    TEST_ASSERT_EQUAL(0, BLE.refused);
}

void test_end_before_begin_does_nothing(void) {
    SteamiRadio radio(board);
    radio.end();
    TEST_ASSERT_EQUAL(0, (int)BLE.calls.size());
    TEST_ASSERT_FALSE(BLE.started);
}

// --------------------------------------------------
// Review of the pull request (#522)
// --------------------------------------------------

void test_float_value_is_rounded_half_to_even(void) {
    // round() of MicroPython: 2.5 -> 2, 3.5 -> 4, -0.5 -> 0, 22.5 -> 22.
    SteamiRadio radio(board);
    radio.advertise("T", 2.5);
    assertFrame(scenarioFrame("T", int16le(2)));
    radio.advertise("T", 3.5);
    assertFrame(scenarioFrame("T", int16le(4)));
    radio.advertise("T", -0.5, 1);
    assertFrame(scenarioFrame("T", int8(0)));
    radio.advertise("T", 22.5f);
    assertFrame(scenarioFrame("T", int16le(22)));
    radio.advertise("T", -2.5);
    assertFrame(scenarioFrame("T", int16le(-2)));
}

void test_set_interval_does_not_truncate(void) {
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    TEST_ASSERT_FALSE(radio.setInterval(65536UL + 100UL));
    TEST_ASSERT_EQUAL(160, BLE.advertisedUnits);
    TEST_ASSERT_TRUE(radio.setInterval(10240UL));
    TEST_ASSERT_EQUAL(16384, BLE.advertisedUnits);
}

void test_empty_name_field_lists_the_address(void) {
    SteamiRadio radio(board);
    radio.listen();
    const Bytes one{0x01, 0x00};
    BLE.hear(OTHER, -60, frame("", &one));
    const std::vector<std::string> names = list(radio);
    TEST_ASSERT_EQUAL(1, (int)names.size());
    TEST_ASSERT_EQUAL_STRING("c0:01:02:03:04:05", names[0].c_str());
    TEST_ASSERT_FALSE(radio.heard(""));
    TEST_ASSERT_EQUAL(1, radio.value("c0:01:02:03:04:05"));
}

void test_scan_stops_before_counting(void) {
    SteamiRadio radio(board);
    radio.scan(100);
    // The last calls: the scan of scan(), then its stop.
    TEST_ASSERT_EQUAL_STRING("stopScan", BLE.calls.back().what.c_str());
    TEST_ASSERT_EQUAL(1, BLE.count("stopScan"));
}

void test_refused_advertisement_stops_the_scan_again(void) {
    // A stopScan() the stack refused would leave the scan running: start() stops it again.
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    radio.listen();
    advance(radio, 300);
    TEST_ASSERT_TRUE(BLE.scanning);
    const int stops = BLE.count("stopScan");
    BLE.failNext = true;
    advance(radio, 300);  // stopScan(), then a refused advertisement
    TEST_ASSERT_EQUAL(stops + 2, BLE.count("stopScan"));
    advance(radio, 50);
    TEST_ASSERT_TRUE(BLE.advertising);
}

void test_alternation_and_ageing_across_the_millis_overflow(void) {
    millisClock() = 0xFFFFFFFFu - 1000u;
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    radio.listen();
    const Bytes one{0x01, 0x00};
    advance(radio, 300);
    TEST_ASSERT_TRUE(BLE.scanning);
    BLE.hear(OTHER, -60, frame("B", &one));
    radio.update();
    for (int i = 0; i < 4; i++) {
        advance(radio, 600);  // crosses 0xFFFFFFFF
    }
    TEST_ASSERT_TRUE(millisClock() < 0x80000000u);
    TEST_ASSERT_EQUAL(0, BLE.refused);
    TEST_ASSERT_EQUAL(5, advertiseStarts());
    TEST_ASSERT_TRUE(radio.heard("B"));  // heard 2400 ms ago
    advance(radio, 600);
    TEST_ASSERT_TRUE(radio.heard("B"));  // 3000 ms
    advance(radio, 1);
    TEST_ASSERT_FALSE(radio.heard("B"));
    TEST_ASSERT_EQUAL(0, (int)list(radio).size());
}

void test_reads_without_radio_do_nothing(void) {
    SteamiBoard local(Wire, SteamiBoardPins::steami());
    local.setLogger(capture);
    BLE.failBegin = true;
    SteamiRadio radio(local);
    TEST_ASSERT_FALSE(radio.begin());
    radio.update();
    TEST_ASSERT_EQUAL(0, (int)list(radio).size());
    TEST_ASSERT_FALSE(radio.received("A"));
    TEST_ASSERT_FALSE(radio.heard("A"));
    TEST_ASSERT_EQUAL(0, radio.rssi("A"));
    TEST_ASSERT_FALSE(radio.hasValue("A"));
    TEST_ASSERT_EQUAL(0, radio.value("A"));
    TEST_ASSERT_FALSE(radio.hasText("A"));
    TEST_ASSERT_EQUAL_STRING("", radio.text("A").c_str());
    TEST_ASSERT_EQUAL(0, (int)BLE.calls.size());
}

void test_stop_advertising_during_a_pending_retry(void) {
    SteamiRadio radio(board);
    BLE.failNext = true;
    radio.advertise("A", 1);
    TEST_ASSERT_FALSE(BLE.advertising);
    radio.stopAdvertising();
    advance(radio, 200);
    TEST_ASSERT_FALSE(BLE.advertising);
    TEST_ASSERT_FALSE(BLE.scanning);
    TEST_ASSERT_EQUAL(1, advertiseStarts());
}

void test_listen_false_during_a_pending_retry(void) {
    SteamiRadio radio(board);
    BLE.failNext = true;
    radio.listen();
    TEST_ASSERT_FALSE(BLE.scanning);
    radio.listen(false);
    advance(radio, 200);
    TEST_ASSERT_FALSE(BLE.scanning);
    TEST_ASSERT_EQUAL(1, BLE.count("scan"));
}

int main(int /* argc */, char** /* argv */) {
    UNITY_BEGIN();
    RUN_TEST(test_creating_touches_no_hardware);
    RUN_TEST(test_begin_starts_the_radio_once);
    RUN_TEST(test_begin_without_the_wireless_stack_reports_e10_once);
    RUN_TEST(test_name_comes_from_the_unique_id_as_in_micropython);
    RUN_TEST(test_name_does_not_follow_the_random_address);
    RUN_TEST(test_int16_frame_is_the_scenario_frame);
    RUN_TEST(test_int8_frame_is_the_relay_frame);
    RUN_TEST(test_frame_without_value_is_the_name_alone);
    RUN_TEST(test_default_name_is_name);
    RUN_TEST(test_float_value_is_rounded);
    RUN_TEST(test_text_frame_has_the_stx_marker);
    RUN_TEST(test_short_text_is_padded_to_three_bytes);
    RUN_TEST(test_longest_text_fills_31_bytes);
    RUN_TEST(test_too_long_name_is_refused);
    RUN_TEST(test_value_out_of_range_is_refused);
    RUN_TEST(test_advertising_alone_is_continuous_and_non_connectable);
    RUN_TEST(test_same_frame_does_not_restart_the_advertisement);
    RUN_TEST(test_set_interval_changes_the_running_advertisement);
    RUN_TEST(test_set_interval_before_advertising);
    RUN_TEST(test_stop_advertising);
    RUN_TEST(test_listening_alone_chains_active_scans);
    RUN_TEST(test_listen_false_stops_at_the_end_of_the_scan);
    RUN_TEST(test_listening_phase_gets_a_random_jitter);
    RUN_TEST(test_jitter_of_the_board_stays_below_128_ms);
    RUN_TEST(test_alternates_advertising_and_listening);
    RUN_TEST(test_advertising_phase_lasts_at_least_the_interval);
    RUN_TEST(test_new_value_during_a_scan_waits_for_the_next_advertising_phase);
    RUN_TEST(test_new_value_during_advertising_phase_is_sent_at_once);
    RUN_TEST(test_stop_advertising_during_alternation_keeps_listening);
    RUN_TEST(test_listen_false_during_alternation_goes_back_to_continuous_advertising);
    RUN_TEST(test_listen_while_advertising_starts_the_alternation);
    RUN_TEST(test_refused_start_is_tried_again);
    RUN_TEST(test_refused_scan_is_tried_again);
    RUN_TEST(test_received_value_and_rssi);
    RUN_TEST(test_received_int8_and_text_values);
    RUN_TEST(test_text_sent_is_the_text_received);
    RUN_TEST(test_other_manufacturer_data_reads_none);
    RUN_TEST(test_first_manufacturer_data_counts);
    RUN_TEST(test_frame_without_manufacturer_data_reads_none);
    RUN_TEST(test_a_device_is_also_found_by_its_address);
    RUN_TEST(test_devices_strongest_first_with_prefix);
    RUN_TEST(test_own_frames_are_not_listed);
    RUN_TEST(test_later_frame_keeps_the_name_and_reads_its_own_value);
    RUN_TEST(test_two_boards_with_one_name_read_the_last_heard);
    RUN_TEST(test_silent_board_ages_out);
    RUN_TEST(test_table_keeps_16_devices_dropping_unnamed_ones_first);
    RUN_TEST(test_scan_blocks_for_the_duration_and_counts);
    RUN_TEST(test_scan_empties_the_table_first);
    RUN_TEST(test_scan_during_alternation_then_resumes);
    RUN_TEST(test_scan_of_zero_ms_does_nothing);
    RUN_TEST(test_scan_after_stop_leaves_the_radio_quiet);
    RUN_TEST(test_end_stops_everything_and_frees_the_handler);
    RUN_TEST(test_end_before_begin_does_nothing);
    RUN_TEST(test_float_value_is_rounded_half_to_even);
    RUN_TEST(test_set_interval_does_not_truncate);
    RUN_TEST(test_empty_name_field_lists_the_address);
    RUN_TEST(test_scan_stops_before_counting);
    RUN_TEST(test_refused_advertisement_stops_the_scan_again);
    RUN_TEST(test_alternation_and_ageing_across_the_millis_overflow);
    RUN_TEST(test_reads_without_radio_do_nothing);
    RUN_TEST(test_stop_advertising_during_a_pending_retry);
    RUN_TEST(test_listen_false_during_a_pending_retry);
    return UNITY_END();
}
