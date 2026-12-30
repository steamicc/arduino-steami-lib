// SPDX-License-Identifier: GPL-3.0-or-later

// SteamiRadio over the host stand-in for STM32duinoBLE (tests/native/helpers/STM32duinoBLE.h),
// which refuses to advertise and scan at once like the BLE HCI Layer stack of the board. The
// frames and the rules are those of tests/test_steami_radio_mock.py of micropython-steami-lib
// v0.64.0, with the same vectors. advance() is loop() calling update() each millisecond.

#include <Arduino.h>
#include <STM32duinoBLE.h>
#include <SteamiPlatform.h>
#include <Wire.h>
#include <string.h>
#include <unity.h>

#include <string>
#include <vector>

#include "SteamiBoard.h"
#include "SteamiButtons.h"
#include "SteamiMemoryBackend.h"
#include "SteamiRadio.h"
#include "SteamiRadioMsg.h"
#include "SteamiRadioTestAccess.h"
#include "SteamiScreen.h"
#include "SteamiTypes.h"

// The example itself: the headers it includes are already there, so only its code enters the
// namespace, with the little of the Arduino core that the host stand-in lacks.
#include <STeaMi.h>
namespace radio_messages {
struct {
    void begin(unsigned long) {}
    explicit operator bool() const { return true; }
    template <typename T>
    void print(const T&) {}
    template <typename T>
    void println(const T&) {}
} Serial;
String operator+(const String& a, const String& b) {
    return String((std::string(a.c_str()) + b.c_str()).c_str());
}
#include "../../../lib/steami_board/examples/RadioMessages/RadioMessages.ino"
}  // namespace radio_messages

namespace {

using Bytes = std::vector<uint8_t>;

std::vector<std::string> lines;
void capture(const char* line) {
    lines.push_back(line);
}

constexpr const char* kE10 =
    "[STeaMi] SteamiRadio: the BLE radio of the STM32WB55 did not start. Install the BLE HCI "
    "Layer wireless stack: https://wiki.steami.cc/docs/software/preparer/pile-radio (E10)";

// Unique ID of a V1c, its name with MicroPython: STeaMi-2C72 (MAC 02:07:53:e0:2c:72).
const uint8_t kUid[12] = {0x1c, 0x00, 0x2c, 0x00, 0x15, 0x50, 0x30, 0x4e, 0x43, 0x35, 0x37, 0x20};

const std::string OTHER = "c0:01:02:03:04:05";
const std::string THIRD = "c0:01:02:03:04:06";

uint8_t noJitter() {
    return 0;
}
uint32_t turnOf300() {
    return 300;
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

/// loop() calling update() each millisecond for `ms` milliseconds. The clock hook, when set, runs
/// at each millisecond as in delay(): what happens on the air meanwhile.
void advance(SteamiRadio& radio, uint32_t ms) {
    for (uint32_t k = 0; k < ms; k++) {
        millisClock() += 1;
        if (clockHook()) {
            clockHook()();
        }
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

// --- The kit's messages ---

namespace msg = steami_radio_msg;

constexpr uint16_t SENDER = 0x1234;   // "1234"
constexpr uint16_t SENDER2 = 0xABCD;  // "ABCD"
constexpr uint16_t OWN = 0x2C72;      // name() is STeaMi-2C72
const std::string OWN_MAC = "c0:ff:ee:00:37:de";

uint8_t msgidStart = 0;
uint8_t startMsgid() {
    return msgidStart;
}

/// The AD structure of a manufacturer data: the whole frame of a message.
Bytes ad(const Bytes& data) {
    Bytes out{static_cast<uint8_t>(data.size() + 1), 0xFF};
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

/// The frames of a message on the air (AD structures), as frames_of() of the MicroPython tests.
std::vector<Bytes> framesOf(uint8_t group, uint16_t sender, uint8_t msgid, uint8_t kind,
                            const Bytes& body) {
    uint8_t frames[msg::MAX_FRAMES][msg::FRAME_MAX];
    uint8_t lens[msg::MAX_FRAMES];
    const uint8_t n =
        msg::encode(group, sender, msgid, kind, body.data(), body.size(), frames, lens);
    std::vector<Bytes> out;
    for (uint8_t i = 0; i < n; i++) {
        out.push_back(ad(Bytes(frames[i], frames[i] + lens[i])));
    }
    return out;
}

void hearMessage(uint16_t sender, uint8_t msgid, uint8_t kind, const Bytes& body, uint8_t group = 0,
                 const std::string& address = OTHER) {
    for (const Bytes& f : framesOf(group, sender, msgid, kind, body)) {
        TEST_ASSERT_TRUE(BLE.hear(address, -50, f));
    }
}

SteamiRadio& listening(SteamiRadio& radio) {
    radio.listen();
    TEST_ASSERT_TRUE(BLE.scanning);
    return radio;
}

/// The advertise() calls the stack took, with the instant of each.
std::vector<FakeBleCall> advertised() {
    std::vector<FakeBleCall> out;
    for (const FakeBleCall& c : BLE.calls) {
        if (c.what == "advertise") {
            out.push_back(c);
        }
    }
    return out;
}

/// The message heard: kind, name, value, sender.
struct Got {
    bool some;
    int kind;
    std::string name;
    std::string value;
    std::string sender;
};

Got receive(SteamiRadio& radio) {
    SteamiRadioMessage m;
    Got g{radio.receive(m), 0, "", "", ""};
    if (g.some) {
        g.kind = m.kind;
        g.name = m.name.c_str();
        g.value = m.value.c_str();
        g.sender = m.sender.c_str();
    }
    return g;
}

void expectGot(SteamiRadio& radio, int kind, const char* name, const char* value,
               const char* sender) {
    const Got g = receive(radio);
    TEST_ASSERT_TRUE(g.some);
    TEST_ASSERT_EQUAL(kind, g.kind);
    TEST_ASSERT_EQUAL_STRING(name, g.name.c_str());
    TEST_ASSERT_EQUAL_STRING(value, g.value.c_str());
    TEST_ASSERT_EQUAL_STRING(sender, g.sender.c_str());
}

void expectNone(SteamiRadio& radio) {
    TEST_ASSERT_FALSE(receive(radio).some);
}

/// Hears `data` (the whole frame) from `address` at each given millisecond of the clock.
std::vector<uint32_t> pendingTimes;
void hearAt(const std::vector<uint32_t>& times, const Bytes& data,
            const std::string& address = OTHER) {
    pendingTimes = times;
    clockHook() = [data, address]() {
        if (!pendingTimes.empty() && millis() >= pendingTimes.front()) {
            pendingTimes.erase(pendingTimes.begin());
            BLE.hear(address, -50, data);
        }
    };
}

/// The first message frame advertised while radio.send(text) runs.
uint32_t firstFrameTime(SteamiRadio& radio, const char* text = "hi") {
    const size_t before = advertised().size();
    TEST_ASSERT_TRUE(radio.send(text));
    const std::vector<FakeBleCall> calls = advertised();
    TEST_ASSERT_TRUE(calls.size() > before);
    return calls[before].at;
}

// --- Screens ---

constexpr int BAND = 24;  // the tenth of 240
SteamiBoard screenBoard(Wire, SteamiBoardPins::steami());

/// A 240 x 240 panel in memory and the screen over it.
struct Panel {
    SteamiMemoryBackend mem;
    SteamiScreen screen;
    explicit Panel(bool beginResult = true)
        : mem(240, 240, true, beginResult), screen(screenBoard) {
        screenBoard.end();
        screenBoard.setLogger(capture);
        screenBoard.setDisplayBackend(mem);
        screen.clear();
        mem.clearCounters();
    }
    ~Panel() { screenBoard.end(); }
    Panel(const Panel&) = delete;
    Panel& operator=(const Panel&) = delete;
    /// Pixels lit in rows [y0, y1) and columns [x0, x1).
    int lit(int x0, int y0, int x1, int y1) const {
        int n = 0;
        for (int y = y0; y < y1; y++) {
            for (int x = x0; x < x1; x++) {
                n += mem.lit(static_cast<int16_t>(x), static_cast<int16_t>(y)) ? 1 : 0;
            }
        }
        return n;
    }
    int litBand() const { return lit(0, 0, 240, BAND); }
    int litBelow() const { return lit(0, BAND, 240, 240); }
};

}  // namespace

// The unique ID of the board under test, in place of the zeros of the host.
void steamiUniqueId(uint8_t id[STEAMI_UNIQUE_ID_SIZE]) {
    static_assert(sizeof(kUid) == STEAMI_UNIQUE_ID_SIZE, "12 bytes");
    memcpy(id, kUid, sizeof(kUid));
}

void setUp(void) {
    BLE.reset();
    SteamiRadioTestAccess::reset();
    SteamiRadioTestAccess::setJitter(noJitter);
    SteamiRadioTestAccess::setTurn(turnOf300);
    SteamiRadioTestAccess::setMsgid(startMsgid);
    msgidStart = 0;
    pendingTimes.clear();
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
        SteamiRadioTestAccess::reset();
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
    TEST_ASSERT_EQUAL(48, BLE.advertisedUnits);  // 30 ms in 0.625 ms steps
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
    SteamiRadioTestAccess::setJitter(fullJitter);
    SteamiRadio radio(board);
    radio.listen();
    advance(radio, 426);
    TEST_ASSERT_EQUAL(1, BLE.count("scan"));
    advance(radio, 1);
    TEST_ASSERT_EQUAL(2, BLE.count("scan"));
}

void test_jitter_of_the_board_stays_below_128_ms(void) {
    SteamiRadioTestAccess::setJitter(nullptr);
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

void test_turns_are_short_and_drawn_at_random(void) {
    static const uint32_t draws[] = {100, 355, 140, 300};
    static int next;
    next = 0;
    SteamiRadioTestAccess::setTurn([] { return draws[next++ % 4]; });
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    radio.listen();
    advance(radio, 99);
    TEST_ASSERT_TRUE(BLE.advertising);
    advance(radio, 1);
    TEST_ASSERT_TRUE(BLE.scanning);
    advance(radio, 354);
    TEST_ASSERT_TRUE(BLE.scanning);
    advance(radio, 1);
    TEST_ASSERT_TRUE(BLE.advertising);
    advance(radio, 139);
    TEST_ASSERT_TRUE(BLE.advertising);
    advance(radio, 1);
    TEST_ASSERT_TRUE(BLE.scanning);
}

void test_turns_of_the_board_last_100_to_355_ms(void) {
    SteamiRadioTestAccess::setTurn(nullptr);
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    radio.listen();
    uint32_t last = millisClock();
    uint32_t shortest = 1000;
    uint32_t longest = 0;
    bool advertising = true;
    for (uint32_t k = 0; k < 200000; k++) {
        advance(radio, 1);
        if (BLE.advertising != advertising) {
            const uint32_t turn = millisClock() - last;
            shortest = turn < shortest ? turn : shortest;
            longest = turn > longest ? turn : longest;
            advertising = BLE.advertising;
            last = millisClock();
        }
    }
    TEST_ASSERT_TRUE(shortest >= 100 && shortest < 110);
    TEST_ASSERT_TRUE(longest <= 355 && longest > 345);
}

void test_sniffing_with_a_frame_keeps_the_long_scans(void) {
    SteamiRadioTestAccess::setTurn([] { return static_cast<uint32_t>(100); });
    SteamiRadio radio(board);
    radio.advertise("A", 1);
    radio.sniff();
    const int scans = BLE.count("scan");
    advance(radio, 299);
    TEST_ASSERT_EQUAL(scans, BLE.count("scan"));
    advance(radio, 1);
    TEST_ASSERT_EQUAL(scans + 1, BLE.count("scan"));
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
        SteamiRadioTestAccess::reset();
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
    TEST_ASSERT_EQUAL(48, BLE.advertisedUnits);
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

// --------------------------------------------------
// Messages: send
// --------------------------------------------------

void test_send_mutes_listening(void) {
    SteamiRadio radio(board);
    listening(radio);
    std::vector<bool> scanned;
    clockHook() = [&scanned]() { scanned.push_back(BLE.scanning); };
    const uint32_t start = millis();
    TEST_ASSERT_TRUE(radio.send("hello"));
    clockHook() = nullptr;
    for (bool s : scanned) {
        TEST_ASSERT_FALSE(s);  // never listening during the send
    }
    const std::vector<Bytes> expected = framesOf(0, OWN, 0, 0, text("hello"));
    TEST_ASSERT_EQUAL(1, (int)expected.size());
    const std::vector<FakeBleCall> rounds = advertised();
    TEST_ASSERT_EQUAL(3, (int)rounds.size());
    for (const FakeBleCall& c : rounds) {
        TEST_ASSERT_TRUE(c.frame == expected[0]);
        TEST_ASSERT_EQUAL(48, c.units);  // 30 ms in 0.625 ms steps
        TEST_ASSERT_FALSE(c.connectable);
        TEST_ASSERT_TRUE(c.accepted);
    }
    // Each frame is held 200 ms: 3 rounds, then the advertisement stops.
    const uint32_t first = rounds[0].at;
    TEST_ASSERT_TRUE(first - start <= 10);  // the scan is stopped first
    TEST_ASSERT_EQUAL(0, rounds[1].at - first - 200);
    TEST_ASSERT_EQUAL(0, rounds[2].at - first - 400);
    TEST_ASSERT_EQUAL(0, millis() - first - 600);
    TEST_ASSERT_FALSE(BLE.advertising);
    TEST_ASSERT_TRUE(BLE.scanning);  // listening is back
    TEST_ASSERT_EQUAL(0, BLE.refused);
}

void test_send_several_frames_in_order_and_rounds(void) {
    SteamiRadio radio(board);
    const std::string a(30, 'a');
    const uint32_t start = millis();
    TEST_ASSERT_TRUE(radio.send(a.c_str()));
    const std::vector<Bytes> expected = framesOf(0, OWN, 0, 0, text(a.c_str()));
    TEST_ASSERT_EQUAL(2, (int)expected.size());
    const std::vector<FakeBleCall> sent = advertised();
    TEST_ASSERT_EQUAL(6, (int)sent.size());
    for (int i = 0; i < 6; i++) {
        TEST_ASSERT_TRUE(sent[i].frame == expected[i % 2]);
    }
    TEST_ASSERT_EQUAL(300 + 6 * 200, millis() - start);
    TEST_ASSERT_FALSE(BLE.advertising);
    TEST_ASSERT_TRUE(BLE.scanning);  // listening started by itself, still on
}

void test_send_resumes_state_advertising_and_listening(void) {
    SteamiRadio radio(board);
    radio.advertise("STeaMi-S", 7);
    radio.listen();
    TEST_ASSERT_TRUE(radio.send("hi"));
    advance(radio, 1000);
    TEST_ASSERT_EQUAL(0, BLE.refused);
    TEST_ASSERT_TRUE(BLE.advertising || BLE.scanning);
    bool sawAdvertising = false;
    bool sawScanning = false;
    for (int i = 0; i < 40; i++) {
        advance(radio, 50);
        sawAdvertising = sawAdvertising || BLE.advertising;
        sawScanning = sawScanning || BLE.scanning;
        if (BLE.advertising) {
            // The state frame is the one back on the air, not a frame of the message.
            assertFrame(scenarioFrame("STeaMi-S", int16le(7)));
        }
    }
    TEST_ASSERT_TRUE(sawAdvertising);
    TEST_ASSERT_TRUE(sawScanning);
}

void test_send_value_kinds(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_TRUE(radio.sendValue("n", 42));
    TEST_ASSERT_TRUE(radio.sendValue("f", 1.5));
    TEST_ASSERT_TRUE(radio.sendValue("t", "ok"));
    TEST_ASSERT_TRUE(radio.sendValue(String("s"), String("x")));
    std::vector<Bytes> expected;
    for (const Bytes& f : framesOf(0, OWN, 0, 1,
                                   bytes("n\0"
                                         "42",
                                         4))) {
        expected.push_back(f);
    }
    for (const Bytes& f : framesOf(0, OWN, 1, 2,
                                   bytes("f\0"
                                         "1.5",
                                         5))) {
        expected.push_back(f);
    }
    for (const Bytes& f : framesOf(0, OWN, 2, 3,
                                   bytes("t\0"
                                         "ok",
                                         4))) {
        expected.push_back(f);
    }
    for (const Bytes& f : framesOf(0, OWN, 3, 3,
                                   bytes("s\0"
                                         "x",
                                         3))) {
        expected.push_back(f);
    }
    const std::vector<FakeBleCall> sent = advertised();
    TEST_ASSERT_EQUAL((int)expected.size() * 3, (int)sent.size());
    for (size_t i = 0; i < expected.size(); i++) {
        for (int round = 0; round < 3; round++) {
            TEST_ASSERT_TRUE(sent[i * 3 + round].frame == expected[i]);
        }
    }
}

void test_send_value_integer_types(void) {
    SteamiRadio radio(board);
    const Bytes body = bytes(
        "n\0"
        "7",
        3);
    TEST_ASSERT_TRUE(radio.sendValue("n", 7));
    TEST_ASSERT_TRUE(radio.sendValue("n", 7L));
    TEST_ASSERT_TRUE(radio.sendValue("n", static_cast<uint8_t>(7)));
    TEST_ASSERT_TRUE(radio.sendValue("n", 0));  // not read as a null text
    const std::vector<FakeBleCall> sent = advertised();
    TEST_ASSERT_EQUAL(12, (int)sent.size());
    for (int i = 0; i < 3; i++) {
        const std::vector<Bytes> f = framesOf(0, OWN, static_cast<uint8_t>(i), 1, body);
        TEST_ASSERT_TRUE(sent[i * 3].frame == f[0]);
    }
    const std::vector<Bytes> zero = framesOf(0, OWN, 3, 1,
                                             bytes("n\0"
                                                   "0",
                                                   3));
    TEST_ASSERT_TRUE(sent[9].frame == zero[0]);
}

void test_unsigned_integers_above_the_signed_range_are_refused(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_TRUE(radio.sendValue("n", 0x7FFFFFFFFFFFFFFFULL));
    const int calls = (int)BLE.calls.size();
    TEST_ASSERT_FALSE(radio.sendValue("n", 0x8000000000000000ULL));  // would arrive negative
    TEST_ASSERT_FALSE(radio.advertise(0xFFFFFFFFFFFFFFFFULL));       // would go out as -1
    TEST_ASSERT_EQUAL(calls, (int)BLE.calls.size());
    TEST_ASSERT_TRUE(radio.sendValue("n", -1LL));
}

void test_a_null_text_is_refused(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_FALSE(radio.send(static_cast<const char*>(nullptr)));
    TEST_ASSERT_FALSE(radio.sendValue("n", static_cast<const char*>(nullptr)));
    TEST_ASSERT_EQUAL(0, (int)BLE.calls.size());
}

void test_msgid_increments_and_wraps(void) {
    msgidStart = 255;
    SteamiRadio radio(board);
    TEST_ASSERT_TRUE(radio.send("a"));
    TEST_ASSERT_TRUE(radio.send("b"));
    const std::vector<FakeBleCall> sent = advertised();
    // [0] length, [1] 0xFF, then the data: marker, group, sender (2), msgid.
    TEST_ASSERT_EQUAL(255, sent[0].frame[6]);
    TEST_ASSERT_EQUAL(0, sent[3].frame[6]);
}

void test_msgid_random_start(void) {
    msgidStart = 3;
    SteamiRadio first(board);
    TEST_ASSERT_TRUE(first.send("a"));
    TEST_ASSERT_EQUAL(3, advertised()[0].frame[6]);
    // With the draw of the library, the start comes from the radio's own random numbers: one per
    // start.
    BLE.reset();
    SteamiRadioTestAccess::reset();
    SteamiRadioTestAccess::setMsgid(nullptr);
    SteamiRadio second(board);
    TEST_ASSERT_TRUE(second.send("a"));
    const uint8_t id = advertised()[0].frame[6];
    TEST_ASSERT_TRUE(second.send("b"));
    TEST_ASSERT_EQUAL(static_cast<uint8_t>(id + 1), advertised()[3].frame[6]);
}

void test_sender_is_the_name_of_the_board(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_EQUAL_STRING("STeaMi-2C72", radio.name().c_str());
    TEST_ASSERT_TRUE(radio.send("x"));
    const Bytes f = advertised()[0].frame;
    TEST_ASSERT_EQUAL(0x72, f[4]);  // 0x2C72, little-endian
    TEST_ASSERT_EQUAL(0x2C, f[5]);
    // The random Bluetooth address (...:37:de) is not the sender.
    TEST_ASSERT_TRUE(f != framesOf(0, 0x37DE, 0, 0, text("x"))[0]);
}

void test_send_too_long(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_FALSE(radio.send(std::string(129, 'a').c_str()));
    std::string accents;
    for (int i = 0; i < 65; i++) {
        accents += "\xc3\xa9";  // 130 bytes
    }
    TEST_ASSERT_FALSE(radio.send(accents.c_str()));
    TEST_ASSERT_FALSE(radio.sendValue("n", std::string(128, 'x').c_str()));  // name, NUL, value
    TEST_ASSERT_EQUAL(0, (int)BLE.calls.size());
    TEST_ASSERT_EQUAL(0, (int)advertised().size());
    TEST_ASSERT_TRUE(radio.send(std::string(128, 'a').c_str()));  // the limit is fine
    TEST_ASSERT_TRUE(advertised().size() > 0);
}

void test_too_long_does_not_use_a_message_number(void) {
    msgidStart = 10;
    SteamiRadio radio(board);
    TEST_ASSERT_FALSE(radio.send(std::string(129, 'a').c_str()));
    TEST_ASSERT_TRUE(radio.send("a"));
    TEST_ASSERT_EQUAL(10, advertised()[0].frame[6]);
}

void test_send_refuses_a_text_that_is_not_utf8(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_FALSE(radio.send("\xff\xfe"));
    TEST_ASSERT_FALSE(radio.sendValue("\xff", 1));
    TEST_ASSERT_FALSE(radio.sendValue(static_cast<const char*>(nullptr), 1));
    TEST_ASSERT_EQUAL(0, (int)BLE.calls.size());
}

void test_send_without_the_radio_does_nothing(void) {
    SteamiBoard local(Wire, SteamiBoardPins::steami());
    local.setLogger(capture);
    BLE.failBegin = true;
    SteamiRadio radio(local);
    TEST_ASSERT_FALSE(radio.send("hello"));
    TEST_ASSERT_FALSE(radio.sendValue("a", 1));
    expectNone(radio);
    TEST_ASSERT_EQUAL(0, (int)BLE.calls.size());
}

void test_send_starts_listening_by_itself(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_TRUE(radio.send("x"));
    advance(radio, 1000);
    TEST_ASSERT_TRUE(BLE.scanning);
}

void test_listen_false_is_honoured_by_send(void) {
    SteamiRadio radio(board);
    radio.listen();
    radio.listen(false);
    advance(radio, 1000);
    TEST_ASSERT_TRUE(radio.send("x"));
    TEST_ASSERT_TRUE(radio.sendValue("n", 1));
    radio.setGroup(3);
    SteamiRadioMessage m;
    TEST_ASSERT_FALSE(radio.receive(m));
    advance(radio, 1000);
    TEST_ASSERT_FALSE(BLE.scanning);
    radio.listen();  // asked again: it listens
    advance(radio, 100);
    TEST_ASSERT_TRUE(BLE.scanning);
}

void test_set_group_starts_listening(void) {
    SteamiRadio radio(board);
    radio.setGroup(2);
    advance(radio, 100);
    TEST_ASSERT_TRUE(BLE.scanning);
}

void test_receive_without_listen_hears_messages(void) {
    SteamiRadio radio(board);
    expectNone(radio);  // starts listening
    advance(radio, 100);
    TEST_ASSERT_TRUE(BLE.scanning);
    hearMessage(SENDER, 1, 0, text("hi"));
    radio.update();
    SteamiRadioMessage m;
    TEST_ASSERT_TRUE(radio.receive(m));
    TEST_ASSERT_EQUAL_STRING("hi", m.value.c_str());
}

void test_send_without_listen_waits_for_quiet_air(void) {
    SteamiRadio radio(board);
    radio.setGroup(0);  // listening starts here
    advance(radio, 1000);
    const uint32_t t = millis();
    hearAt({t, t + 200, t + 400}, framesOf(0, SENDER, 1, 0, text("x"))[0]);
    advance(radio, 100);
    const uint32_t first = firstFrameTime(radio);
    clockHook() = nullptr;
    TEST_ASSERT_TRUE(first >= t + 400 + 300);
}

void test_first_message_listens_for_the_quiet_time(void) {
    SteamiRadio radio(board);  // never listened before
    const uint32_t start = millis();
    const uint32_t first = firstFrameTime(radio);
    TEST_ASSERT_TRUE(first - start >= 300);
    TEST_ASSERT_TRUE(first - start <= 330);
}

void test_set_group_then_send_listens_for_the_quiet_time(void) {
    SteamiRadio radio(board);
    const uint32_t start = millis();
    radio.setGroup(1);
    const uint32_t first = firstFrameTime(radio);
    TEST_ASSERT_TRUE(first - start >= 300);
    TEST_ASSERT_TRUE(first - start <= 330);
}

void test_receive_then_send_listens_for_the_quiet_time(void) {
    SteamiRadio radio(board);
    const uint32_t start = millis();
    expectNone(radio);
    const uint32_t first = firstFrameTime(radio);
    TEST_ASSERT_TRUE(first - start >= 300);
    TEST_ASSERT_TRUE(first - start <= 330);
}

void test_explicit_listen_then_send_does_not_wait(void) {
    SteamiRadio radio(board);
    radio.listen();
    const uint32_t start = millis();
    TEST_ASSERT_TRUE(firstFrameTime(radio) - start <= 10);
}

void test_first_message_hears_a_board_during_that_time(void) {
    SteamiRadio radio(board);
    const uint32_t start = millis();
    hearAt({start + 250}, framesOf(0, SENDER, 1, 0, text("x"))[0]);
    const uint32_t first = firstFrameTime(radio);
    clockHook() = nullptr;
    TEST_ASSERT_TRUE(first >= start + 250 + 300);
}

void test_message_while_already_listening_and_quiet_is_immediate(void) {
    SteamiRadio radio(board);
    listening(radio);
    advance(radio, 1000);
    const uint32_t start = millis();
    TEST_ASSERT_TRUE(firstFrameTime(radio) - start <= 10);
}

void test_send_value_bool_is_an_int(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_TRUE(radio.sendValue("ok", true));
    TEST_ASSERT_TRUE(radio.sendValue("ko", false));
    const std::vector<FakeBleCall> sent = advertised();
    TEST_ASSERT_EQUAL(6, (int)sent.size());
    const Bytes ok = framesOf(0, OWN, 0, 1,
                              bytes("ok\0"
                                    "1",
                                    4))[0];
    const Bytes ko = framesOf(0, OWN, 1, 1,
                              bytes("ko\0"
                                    "0",
                                    4))[0];
    for (int i = 0; i < 3; i++) {
        TEST_ASSERT_TRUE(sent[i].frame == ok);
        TEST_ASSERT_TRUE(sent[3 + i].frame == ko);
    }
}

void test_send_value_refuses_nan_and_inf(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_FALSE(radio.sendValue("x", NAN));
    TEST_ASSERT_FALSE(radio.sendValue("x", INFINITY));
    TEST_ASSERT_FALSE(radio.sendValue("x", -INFINITY));
    TEST_ASSERT_FALSE(radio.sendValue("x", (float)NAN));
    TEST_ASSERT_EQUAL(0, (int)advertised().size());
    TEST_ASSERT_TRUE(radio.sendValue("x", 1.5));
}

void test_non_finite_float_heard_is_dropped(void) {
    SteamiRadio radio(board);
    listening(radio);
    hearMessage(SENDER, 1, 2,
                bytes("x\0"
                      "nan",
                      5));
    hearMessage(SENDER, 2, 2,
                bytes("x\0"
                      "-inf",
                      6));
    expectNone(radio);
}

void test_send_reports_a_frame_the_stack_never_took(void) {
    SteamiRadio radio(board);
    BLE.failNext = true;                // the first frame of the first round
    TEST_ASSERT_TRUE(radio.send("x"));  // the next rounds repeat it
    TEST_ASSERT_EQUAL(1, BLE.refused);
    TEST_ASSERT_EQUAL(3, (int)advertised().size());
}

// --------------------------------------------------
// Messages: group
// --------------------------------------------------

void test_set_group_goes_into_the_frames(void) {
    SteamiRadio radio(board);
    radio.setGroup(255);
    TEST_ASSERT_TRUE(radio.send("g"));
    TEST_ASSERT_TRUE(advertised()[0].frame == framesOf(255, OWN, 0, 0, text("g"))[0]);
}

void test_other_groups_do_not_fill_the_reassembler(void) {
    SteamiRadio radio(board);
    listening(radio);
    const Bytes body(30, 'y');  // two frames
    const std::vector<Bytes> ours = framesOf(0, SENDER, 1, 0, body);
    BLE.hear(OTHER, -50, ours[0]);
    advance(radio, 1);
    for (uint16_t sender = 1; sender <= 20; sender++) {  // a room of another group
        BLE.hear(THIRD, -50, framesOf(7, sender, 1, 0, body)[0]);
        advance(radio, 1);  // so ours is the oldest, the first to go from a full table
    }
    BLE.hear(OTHER, -50, ours[1]);
    expectGot(radio, 0, "", std::string(30, 'y').c_str(), "1234");
}

void test_group_filter(void) {
    SteamiRadio radio(board);
    listening(radio);
    radio.setGroup(4);
    hearMessage(SENDER, 1, 0, text("zero"), 0);
    expectNone(radio);
    hearMessage(SENDER, 2, 0, text("four"), 4);
    expectGot(radio, 0, "", "four", "1234");
    expectNone(radio);
}

// --------------------------------------------------
// Messages: receive
// --------------------------------------------------

void test_receive_before_anything_is_none(void) {
    SteamiRadio radio(board);
    expectNone(radio);
}

void test_receive_fifo_order(void) {
    SteamiRadio radio(board);
    listening(radio);
    hearMessage(SENDER, 1, 0, text("first"));
    hearMessage(SENDER2, 1, 1,
                bytes("n\0"
                      "42",
                      4),
                0, THIRD);
    hearMessage(SENDER, 2, 3,
                bytes("t\0"
                      "\xc3\xa7",
                      4));
    expectGot(radio, 0, "", "first", "1234");
    expectGot(radio, 1, "n", "42", "ABCD");
    expectGot(radio, 3, "t", "\xc3\xa7", "1234");
    expectNone(radio);
}

void test_receive_value_kinds(void) {
    SteamiRadio radio(board);
    listening(radio);
    hearMessage(SENDER, 1, 2,
                bytes("pi\0"
                      "3.5",
                      6));
    hearMessage(SENDER, 2, 1,
                bytes("n\0"
                      "-7",
                      4));
    expectGot(radio, 2, "pi", "3.5", "1234");
    expectGot(radio, 1, "n", "-7", "1234");
}

void test_sender_is_hex_with_leading_zeros(void) {
    SteamiRadio radio(board);
    listening(radio);
    hearMessage(0x00AB, 1, 0, text("x"));
    expectGot(radio, 0, "", "x", "00AB");
}

void test_queue_overflow_drops_the_oldest(void) {
    SteamiRadio radio(board);
    listening(radio);
    for (int i = 0; i < 9; i++) {
        hearMessage(SENDER, static_cast<uint8_t>(i), 0, Bytes{static_cast<uint8_t>('A' + i)});
    }
    const char* expected[] = {"B", "C", "D", "E", "F", "G", "H", "I"};  // "A" was lost
    for (const char* e : expected) {
        expectGot(radio, 0, "", e, "1234");
    }
    expectNone(radio);
}

void test_interleaved_senders_are_both_reassembled(void) {
    SteamiRadio radio(board);
    listening(radio);
    std::string accents;
    for (int i = 0; i < 30; i++) {
        accents += "\xc3\xa9";  // 60 bytes: 3 frames
    }
    const std::vector<Bytes> one = framesOf(0, SENDER, 5, 0, text(accents.c_str()));
    const std::vector<Bytes> two = framesOf(0, SENDER2, 5, 0, text(std::string(50, 'z').c_str()));
    TEST_ASSERT_EQUAL(3, (int)one.size());
    TEST_ASSERT_EQUAL(3, (int)two.size());
    for (size_t i = 0; i < 3; i++) {
        TEST_ASSERT_TRUE(BLE.hear(OTHER, -50, one[i]));
        TEST_ASSERT_TRUE(BLE.hear(THIRD, -50, two[i]));
    }
    const Got a = receive(radio);
    const Got b = receive(radio);
    TEST_ASSERT_TRUE(a.some && b.some);
    const Got& e = a.sender == "1234" ? a : b;
    const Got& z = a.sender == "1234" ? b : a;
    TEST_ASSERT_EQUAL_STRING(accents.c_str(), e.value.c_str());
    TEST_ASSERT_EQUAL_STRING("ABCD", z.sender.c_str());
    TEST_ASSERT_EQUAL_STRING(std::string(50, 'z').c_str(), z.value.c_str());
    expectNone(radio);
}

void test_frames_out_of_order(void) {
    SteamiRadio radio(board);
    listening(radio);
    const std::vector<Bytes> fs = framesOf(0, SENDER, 9, 0, text(std::string(50, 'x').c_str()));
    for (size_t i = fs.size(); i > 0; i--) {
        BLE.hear(OTHER, -50, fs[i - 1]);
    }
    expectGot(radio, 0, "", std::string(50, 'x').c_str(), "1234");
}

void test_repeated_rounds_give_one_message(void) {
    SteamiRadio radio(board);
    listening(radio);
    for (int i = 0; i < 3; i++) {
        hearMessage(SENDER, 1, 0, text("once"));
    }
    expectGot(radio, 0, "", "once", "1234");
    expectNone(radio);
}

void test_reboot_same_msgid_comes_through_after_10_seconds(void) {
    SteamiRadio radio(board);
    listening(radio);
    hearMessage(SENDER, 7, 0, text("before"));
    expectGot(radio, 0, "", "before", "1234");
    advance(radio, 2000);
    hearMessage(SENDER, 7, 0, text("after"));
    expectNone(radio);  // 2 s later: a repeat
    advance(radio, 9000);
    hearMessage(SENDER, 7, 0, text("after"));
    expectGot(radio, 0, "", "after", "1234");  // 11 s later
}

void test_malformed_body_is_dropped(void) {
    SteamiRadio radio(board);
    listening(radio);
    hearMessage(SENDER, 1, 0, bytes("\xff\xfe", 2));  // not UTF-8
    hearMessage(SENDER, 2, 1, text("no separator"));
    hearMessage(SENDER, 3, 1,
                bytes("n\0"
                      "abc",
                      5));  // not an integer
    hearMessage(SENDER, 4, 0, text("fine"));
    expectGot(radio, 0, "", "fine", "1234");
    expectNone(radio);
}

void test_garbage_frames_do_not_crash(void) {
    SteamiRadio radio(board);
    listening(radio);
    BLE.hear(OTHER, -50, ad(bytes("\x03\x00\x34\x12\x01\x00\x00", 7)));
    BLE.hear(OTHER, -50,
             ad(bytes("\x03\x00\x34\x12\x01\x21\x09"
                      "ab",
                      9)));
    expectNone(radio);
}

void test_own_frames_are_ignored(void) {
    SteamiRadio radio(board);
    listening(radio);
    for (const Bytes& f : framesOf(0, SENDER, 1, 0, text("echo"))) {
        BLE.hear(OWN_MAC, -20, f);
    }
    expectNone(radio);
}

// --------------------------------------------------
// Messages and state frames side by side
// --------------------------------------------------

void test_state_and_messages_coexist(void) {
    SteamiRadio radio(board);
    listening(radio);
    const Bytes hey = text("\x02hey");
    BLE.hear(OTHER, -60, frame("KA", &hey));
    hearMessage(SENDER, 1, 0, text("msg"));
    TEST_ASSERT_TRUE(radio.hasText("KA"));
    TEST_ASSERT_EQUAL_STRING("hey", radio.text("KA").c_str());
    expectGot(radio, 0, "", "msg", "1234");
    expectNone(radio);
    // A message frame is not a device: neither listed nor "received".
    const std::vector<std::string> names = list(radio);
    TEST_ASSERT_EQUAL(1, (int)names.size());
    TEST_ASSERT_EQUAL_STRING("KA", names[0].c_str());
    TEST_ASSERT_TRUE(radio.received("KA"));
    TEST_ASSERT_FALSE(radio.received("KA"));
}

void test_state_values_that_start_with_the_marker_stay_values(void) {
    SteamiRadio radio(board);
    listening(radio);
    const Bytes one{0x03};
    const Bytes two{0x03, 0x01};
    BLE.hear(OTHER, -60, frame("A", &one));
    BLE.hear(THIRD, -60, frame("B", &two));
    TEST_ASSERT_EQUAL(3, radio.value("A"));
    TEST_ASSERT_EQUAL(259, radio.value("B"));
    expectNone(radio);
}

void test_message_frame_alone_adds_no_device(void) {
    SteamiRadio radio(board);
    listening(radio);
    hearMessage(SENDER, 1, 0, text("msg"));
    TEST_ASSERT_EQUAL(0, (int)list(radio).size());
    TEST_ASSERT_FALSE(radio.heard(OTHER.c_str()));
    expectGot(radio, 0, "", "msg", "1234");
}

void test_scan_still_works_and_ignores_messages(void) {
    SteamiRadio radio(board);
    const Bytes data{0x01, 0x02};
    clockHook() = [&data]() {
        if (millis() == 1010) {
            BLE.hear(OTHER, -60, frame("STeaMi-S", &data));
            const std::vector<Bytes> fs = framesOf(0, SENDER, 1, 0, text("msg"));
            BLE.hear(THIRD, -60, fs[0]);
        }
    };
    TEST_ASSERT_EQUAL(1, radio.scan(100));
    clockHook() = nullptr;
}

// --------------------------------------------------
// Activity icons
// --------------------------------------------------

void test_activity_is_off_by_default(void) {
    Panel panel;
    SteamiRadio radio(board);
    listening(radio);
    TEST_ASSERT_TRUE(radio.send("hi"));
    hearMessage(SENDER, 1, 0, text("hello"));
    advance(radio, 1000);
    TEST_ASSERT_TRUE(receive(radio).some);
    TEST_ASSERT_EQUAL(0, (int)panel.mem.pixelCalls());
    TEST_ASSERT_EQUAL(0, (int)panel.mem.fillRectCalls());
    TEST_ASSERT_EQUAL(0, (int)panel.mem.showCalls());
}

void test_activity_send_icon_points_right_in_the_band(void) {
    Panel panel;
    SteamiRadio radio(board);
    listening(radio);
    radio.showActivity(panel.screen);
    TEST_ASSERT_EQUAL(0, (int)panel.mem.showCalls());  // nothing drawn yet
    int shown = -1;
    int litDuring = -1;
    int leftOfCenter = -1;
    clockHook() = [&]() {
        if (shown < 0) {
            shown = static_cast<int>(panel.mem.showCalls());
            litDuring = panel.litBand();
            leftOfCenter = panel.lit(0, 0, 117, BAND);
        }
    };
    TEST_ASSERT_TRUE(radio.send("hi"));
    clockHook() = nullptr;
    TEST_ASSERT_EQUAL(1, shown);  // drawn and shown before the first millisecond ran
    TEST_ASSERT_TRUE(litDuring > 0);
    TEST_ASSERT_EQUAL(0, leftOfCenter);         // waves to the right, centre at 117
    TEST_ASSERT_FALSE(panel.mem.lit(117, 12));  // no dot when sending
    TEST_ASSERT_EQUAL(0, panel.litBelow());
    // The band is cleared at the end, and shown a second time.
    TEST_ASSERT_EQUAL(0, panel.litBand());
    TEST_ASSERT_EQUAL(2, (int)panel.mem.showCalls());
}

void test_activity_receive_icon_points_left_with_a_dot_then_clears(void) {
    Panel panel;
    SteamiRadio radio(board);
    listening(radio);
    radio.showActivity(panel.screen);
    hearMessage(SENDER, 5, 0, text("hello"));
    TEST_ASSERT_EQUAL(0, (int)panel.mem.showCalls());  // the callback draws nothing
    advance(radio, 1);
    TEST_ASSERT_EQUAL(1, (int)panel.mem.showCalls());
    TEST_ASSERT_TRUE(panel.litBand() > 0);
    TEST_ASSERT_EQUAL(0, panel.litBelow());
    TEST_ASSERT_EQUAL(0, panel.lit(125, 0, 240, BAND));  // waves to the left, centre at 123
    TEST_ASSERT_TRUE(panel.mem.lit(123, 12));            // the filled dot
    TEST_ASSERT_TRUE(panel.mem.lit(122, 12) && panel.mem.lit(124, 12));
    // Still shown at 498 ms, cleared at 500 ms, once.
    advance(radio, 498);
    TEST_ASSERT_TRUE(panel.litBand() > 0);
    TEST_ASSERT_EQUAL(1, (int)panel.mem.showCalls());
    advance(radio, 5);
    TEST_ASSERT_EQUAL(0, panel.litBand());
    TEST_ASSERT_EQUAL(2, (int)panel.mem.showCalls());
    advance(radio, 2000);
    TEST_ASSERT_EQUAL(2, (int)panel.mem.showCalls());
    // The message is in the queue all along.
    expectGot(radio, 0, "", "hello", "1234");
}

void test_activity_band_is_all_that_is_touched(void) {
    Panel panel;
    SteamiRadio radio(board);
    listening(radio);
    radio.showActivity(panel.screen);
    TEST_ASSERT_TRUE(radio.send("hi"));
    hearMessage(SENDER, 5, 0, text("hello"));
    advance(radio, 1);
    advance(radio, 600);
    TEST_ASSERT_EQUAL(0, panel.litBelow());
    TEST_ASSERT_EQUAL(0, panel.litBand());  // and cleared at the end
    TEST_ASSERT_EQUAL(0, (int)panel.mem.outOfBounds());
}

void test_activity_leaves_the_title_alone(void) {
    // RadioMessages shows the name of the board as a title, below the band of the icons.
    for (int16_t size : {static_cast<int16_t>(128), static_cast<int16_t>(240)}) {
        SteamiBoard local(Wire, SteamiBoardPins::steami());
        SteamiMemoryBackend mem(size, size, size == 240);
        local.setDisplayBackend(mem);
        SteamiScreen screen(local);
        TEST_ASSERT_TRUE(screen.begin());
        screen.title("STeaMi-2C72");
        const std::vector<uint16_t> before = mem.pixels();
        TEST_ASSERT_TRUE(mem.litCount() > 0);
        SteamiRadio radio(board);
        radio.showActivity(screen);
        TEST_ASSERT_TRUE(radio.send("hi"));  // the icon, then the band cleared
        TEST_ASSERT_TRUE(before == mem.pixels());
        radio.end();
    }
}

/// The columns lit on each row of the band of a size x size panel while the icon is shown: the one
/// of a message sent (out = true) or received.
std::vector<std::vector<int>> activityIcon(int16_t size, bool out) {
    SteamiBoard local(Wire, SteamiBoardPins::steami());
    SteamiMemoryBackend mem(size, size, size == 240);
    local.setDisplayBackend(mem);
    SteamiScreen screen(local);
    TEST_ASSERT_TRUE(screen.begin());
    screen.clear();
    mem.clearCounters();
    SteamiRadio radio(board);
    listening(radio);
    radio.showActivity(screen);
    std::vector<uint16_t> shown;
    if (out) {
        clockHook() = [&]() {
            if (shown.empty()) {
                shown = mem.pixels();
            }
        };
        TEST_ASSERT_TRUE(radio.send("hi"));
        clockHook() = nullptr;
    } else {
        hearMessage(SENDER, 5, 0, text("hello"));
        advance(radio, 1);
        shown = mem.pixels();
    }
    TEST_ASSERT_EQUAL(size * size, (int)shown.size());
    TEST_ASSERT_EQUAL(0, (int)mem.outOfBounds());
    std::vector<std::vector<int>> rows(static_cast<size_t>(size / 10));
    for (int i = 0; i < size * size; i++) {
        if (shown[static_cast<size_t>(i)] != 0) {
            TEST_ASSERT_LESS_THAN(size / 10, i / size);  // nothing below the band
            rows[static_cast<size_t>(i / size)].push_back(i % size);
        }
    }
    radio.end();
    return rows;
}

void expectColumns(const std::vector<int>& expected, const std::vector<int>& columns) {
    TEST_ASSERT_EQUAL(expected.size(), columns.size());
    if (!expected.empty()) {  // Unity refuses to compare nothing
        TEST_ASSERT_EQUAL_INT_ARRAY(expected.data(), columns.data(), expected.size());
    }
}

void test_activity_icon_is_readable_on_a_128_px_screen(void) {
    // The three waves touched each other: a blot, without a direction.
    const std::vector<std::vector<int>> sent = activityIcon(128, true);
    const std::vector<std::vector<int>> got = activityIcon(128, false);
    // Across the middle: two waves of one pixel, two dark pixels between them.
    expectColumns({64, 67}, sent[6]);
    // The one received: the same waves turned to the left, and a dot on their right.
    expectColumns({61, 64, 66, 67, 68}, got[6]);
    for (size_t y = 0; y < sent.size(); y++) {
        std::vector<int> waves;
        for (int x : got[y]) {
            if (y < 5 || y > 7 || x < 66) {  // without the dot
                waves.insert(waves.begin(), 128 - x);
            }
        }
        expectColumns(sent[y], waves);
    }
}

void test_activity_icon_has_three_waves_on_a_240_px_screen(void) {
    expectColumns({120, 123, 126}, activityIcon(240, true)[12]);
    expectColumns({114, 117, 120, 122, 123, 124}, activityIcon(240, false)[12]);
}

void test_activity_off_forgets_the_screen(void) {
    Panel panel;
    SteamiRadio radio(board);
    listening(radio);
    radio.showActivity(panel.screen);
    radio.showActivity(panel.screen, false);
    TEST_ASSERT_TRUE(radio.send("hi"));
    hearMessage(SENDER, 5, 0, text("hello"));
    advance(radio, 1000);
    TEST_ASSERT_EQUAL(0, (int)panel.mem.showCalls());
    TEST_ASSERT_EQUAL(0, panel.litBand());
}

void test_activity_a_send_clears_a_received_icon(void) {
    // The received icon is on the band when a send starts: the band is cleared at the end of the
    // send and nothing is left on it.
    Panel panel;
    SteamiRadio radio(board);
    listening(radio);
    radio.showActivity(panel.screen);
    hearMessage(SENDER, 5, 0, text("hello"));
    radio.update();  // drawn
    TEST_ASSERT_TRUE(panel.litBand() > 0);
    TEST_ASSERT_TRUE(radio.send("reply"));
    TEST_ASSERT_EQUAL(0, panel.litBand());
    advance(radio, 2000);
    TEST_ASSERT_EQUAL(0, panel.litBand());
}

void test_activity_broken_screen_never_breaks_the_radio(void) {
    Panel broken(false);  // the panel does not begin: every drawing call does nothing
    SteamiRadio radio(board);
    radio.advertise("STeaMi-S", 7);
    radio.listen();
    radio.showActivity(broken.screen);
    TEST_ASSERT_TRUE(radio.send("hi"));
    advance(radio, 1000);
    TEST_ASSERT_EQUAL(0, BLE.refused);
    TEST_ASSERT_TRUE(BLE.advertising || BLE.scanning);
    for (int i = 0; i < 40 && !BLE.scanning; i++) {
        advance(radio, 50);
    }
    TEST_ASSERT_TRUE(BLE.scanning);
    hearMessage(SENDER, 9, 0, text("hello"));
    advance(radio, 600);
    expectGot(radio, 0, "", "hello", "1234");
    TEST_ASSERT_EQUAL(0, (int)broken.mem.pixelCalls());
}

/// Shows the received icon of a message on `panel`, not yet cleared.
void showReceivedIcon(SteamiRadio& radio, Panel& panel) {
    radio.showActivity(panel.screen);
    hearMessage(SENDER, 5, 0, text("hello"));
    advance(radio, 10);  // drawn, not yet cleared
    TEST_ASSERT_TRUE(panel.litBand() > 0);
}

void test_activity_off_clears_a_shown_icon(void) {
    Panel panel;
    SteamiRadio radio(board);
    listening(radio);
    showReceivedIcon(radio, panel);
    const uint32_t shows = panel.mem.showCalls();
    radio.showActivity(panel.screen, false);
    TEST_ASSERT_EQUAL(0, panel.litBand());
    TEST_ASSERT_EQUAL(shows + 1, panel.mem.showCalls());
    advance(radio, 1000);
    TEST_ASSERT_EQUAL(shows + 1, panel.mem.showCalls());  // the pending clear was cancelled
}

void test_activity_other_screen_clears_the_old_one(void) {
    Panel old;
    SteamiRadio radio(board);
    listening(radio);
    showReceivedIcon(radio, old);
    const uint32_t shows = old.mem.showCalls();
    // The second panel takes the board's backend: the first one keeps its own pixels to check.
    SteamiMemoryBackend other(240, 240, true);
    SteamiBoard otherBoard(Wire, SteamiBoardPins::steami());
    otherBoard.setLogger(capture);
    otherBoard.setDisplayBackend(other);
    SteamiScreen screen(otherBoard);
    screen.clear();
    other.clearCounters();
    radio.showActivity(screen);
    TEST_ASSERT_EQUAL(0, old.litBand());
    TEST_ASSERT_EQUAL(shows + 1, old.mem.showCalls());
    TEST_ASSERT_EQUAL(0, (int)other.showCalls());
    advance(radio, 1000);
    TEST_ASSERT_EQUAL(shows + 1, old.mem.showCalls());
    TEST_ASSERT_EQUAL(0, (int)other.showCalls());
    otherBoard.end();
}

void test_activity_end_clears_a_shown_icon(void) {
    Panel panel;
    SteamiRadio radio(board);
    listening(radio);
    showReceivedIcon(radio, panel);
    const uint32_t shows = panel.mem.showCalls();
    radio.end();
    TEST_ASSERT_EQUAL(0, panel.litBand());
    TEST_ASSERT_EQUAL(shows + 1, panel.mem.showCalls());
    advance(radio, 1000);
    TEST_ASSERT_EQUAL(shows + 1, panel.mem.showCalls());
}

void test_end_forgets_the_queue(void) {
    SteamiRadio radio(board);
    listening(radio);
    hearMessage(SENDER, 1, 0, text("kept?"));
    radio.update();
    radio.end();
    TEST_ASSERT_TRUE(radio.begin());
    expectNone(radio);
}

void test_end_forgets_a_half_received_message(void) {
    SteamiRadio radio(board);
    listening(radio);
    const std::vector<Bytes> f = framesOf(0, SENDER, 1, 0, Bytes(30, 'y'));  // two frames
    BLE.hear(OTHER, -50, f[0]);
    radio.update();
    radio.end();
    listening(radio);
    BLE.hear(OTHER, -50, f[1]);
    radio.update();
    expectNone(radio);
}

void test_activity_no_clear_when_no_icon_shown(void) {
    Panel panel;
    SteamiRadio radio(board);
    listening(radio);
    radio.showActivity(panel.screen);
    radio.showActivity(panel.screen, false);
    radio.end();
    TEST_ASSERT_EQUAL(0, (int)panel.mem.showCalls());
    TEST_ASSERT_EQUAL(0, (int)panel.mem.fillRectCalls());
}

void loopRadioMessages(uint32_t ms) {
    const uint32_t start = millis();
    while (millis() - start < ms) {
        radio_messages::loop();
    }
}

void test_radio_messages_example_keeps_the_receive_icon(void) {
    // Its drawing of the message cleared the whole screen, and the icon just drawn with it.
    for (int16_t size : {static_cast<int16_t>(128), static_cast<int16_t>(240)}) {
        SteamiMemoryBackend mem(size, size, size == 240);
        Steami.end();
        Steami.setDisplayBackend(mem);
        const auto pixels = [&](int from, int to) {  // the rows [from, to)
            const std::vector<uint16_t> all = mem.pixels();
            return std::vector<uint16_t>(all.begin() + from * size, all.begin() + to * size);
        };
        const int band = size / 10;
        const std::vector<uint16_t> dark(static_cast<size_t>(band * size), 0);
        radio_messages::setup();
        TEST_ASSERT_TRUE(radio_messages::running);
        const std::vector<uint16_t> top = pixels(band, size / 4);
        const std::vector<uint16_t> bottom = pixels(size * 3 / 4, size);

        hearMessage(SENDER, 1, 0, text("a long message"));
        loopRadioMessages(400);
        TEST_ASSERT_FALSE(dark == pixels(0, band));  // the icon is still there
        loopRadioMessages(200);
        TEST_ASSERT_TRUE(dark == pixels(0, band));  // cleared by the radio after 0.5 s
        // A shorter message leaves nothing of the one before, nor touches the two other texts.
        hearMessage(SENDER, 2, 0, text("hi"));
        loopRadioMessages(600);
        const std::vector<uint16_t> after = mem.pixels();
        TEST_ASSERT_TRUE(top == pixels(band, size / 4));
        TEST_ASSERT_TRUE(bottom == pixels(size * 3 / 4, size));
        radio_messages::radio.end();
        radio_messages::setup();
        hearMessage(SENDER, 3, 0, text("hi"));
        loopRadioMessages(600);
        TEST_ASSERT_TRUE(after == mem.pixels());
        TEST_ASSERT_EQUAL(0, (int)mem.outOfBounds());
        radio_messages::radio.end();
        Steami.end();
    }
}

void test_radio_messages_example_never_shows_a_cut_value(void) {
    // "temperature -123.5" on one line was cut to "temperature -12", which looks like a value.
    for (int16_t size : {static_cast<int16_t>(128), static_cast<int16_t>(240)}) {
        const auto shown = [&](uint8_t kind, const Bytes& payload) {
            SteamiMemoryBackend mem(size, size, size == 240);
            Steami.end();
            Steami.setDisplayBackend(mem);
            radio_messages::setup();
            hearMessage(SENDER, 1, kind, payload);
            loopRadioMessages(600);
            const std::vector<uint16_t> pixels = mem.pixels();
            TEST_ASSERT_EQUAL(0, (int)mem.outOfBounds());
            radio_messages::radio.end();
            Steami.end();
            return pixels;
        };
        const auto named = [](const std::string& name, const std::string& value) {
            Bytes payload(name.begin(), name.end());
            payload.push_back(0);
            payload.insert(payload.end(), value.begin(), value.end());
            return payload;
        };
        const auto whole = shown(2, named("temperature", "-123.5"));
        TEST_ASSERT_FALSE(whole == shown(2, named("temperature", "-12")));
        TEST_ASSERT_FALSE(whole == shown(2, named("temperature", "-123")));
        TEST_ASSERT_FALSE(whole == shown(2, named("pressure", "-123.5")));
        // A text too long for the screen says so: it ends with "...".
        const auto cut = shown(0, text("temperature: -12.5"));
        TEST_ASSERT_FALSE(cut == shown(0, text("temperature: -1")));
        TEST_ASSERT_TRUE(cut == shown(0, text("temperature:...")));
        // 15 characters fit. An accented letter (2 bytes) counts for one, and is never cut in half.
        TEST_ASSERT_FALSE(shown(0, text("123456789012345")) == shown(0, text("123456789012...")));
        TEST_ASSERT_FALSE(shown(0, text("\xc3\xa9t\xc3\xa9 \xc3\xa0 la plage!")) ==
                          shown(0, text("\xc3\xa9t\xc3\xa9 \xc3\xa0 la plage?")));
        const auto accented = shown(0, text("12345678901\xc3\xa9 trop long"));
        TEST_ASSERT_TRUE(accented == shown(0, text("12345678901\xc3\xa9...")));
        TEST_ASSERT_FALSE(accented == shown(0, text("12345678901...")));
    }
}

// --------------------------------------------------
// Listen before talking
// --------------------------------------------------

void test_send_waits_while_another_board_sends(void) {
    SteamiRadio radio(board);
    listening(radio);
    advance(radio, 1000);
    const uint32_t t = millis();
    // Another board, in a group that is not ours, is heard at t, t+200, t+400.
    hearAt({t, t + 200, t + 400}, framesOf(7, SENDER, 1, 0, text("x"))[0]);
    advance(radio, 100);
    const uint32_t first = firstFrameTime(radio);
    clockHook() = nullptr;
    TEST_ASSERT_TRUE(first >= t + 400 + 300);
    TEST_ASSERT_TRUE(first <= t + 400 + 300 + 20);
}

void test_send_is_immediate_when_quiet(void) {
    SteamiRadio radio(board);
    listening(radio);
    advance(radio, 1000);
    hearMessage(SENDER, 1, 0, text("old"));
    advance(radio, 300);
    const uint32_t start = millis();
    TEST_ASSERT_TRUE(firstFrameTime(radio) - start <= 10);
}

void test_send_wait_is_capped_at_3_seconds(void) {
    SteamiRadio radio(board);
    listening(radio);
    advance(radio, 1000);
    const uint32_t t = millis();
    std::vector<uint32_t> times;
    for (uint32_t k = t; k < t + 6000; k += 100) {
        times.push_back(k);
    }
    hearAt(times, framesOf(0, SENDER, 1, 0, text("other"))[0]);
    advance(radio, 50);
    const uint32_t start = millis();
    const uint32_t first = firstFrameTime(radio);
    clockHook() = nullptr;
    TEST_ASSERT_TRUE(first >= start + 3000);
    TEST_ASSERT_TRUE(first <= start + 3020);
}

void test_state_frames_do_not_block_a_send(void) {
    SteamiRadio radio(board);
    listening(radio);
    advance(radio, 1000);
    const uint32_t t = millis();
    std::vector<uint32_t> times;
    for (uint32_t k = t; k < t + 2000; k += 50) {
        times.push_back(k);
    }
    const Bytes data = text("\x02hey");
    hearAt(times, frame("KA", &data));
    const uint32_t first = firstFrameTime(radio);
    clockHook() = nullptr;
    TEST_ASSERT_TRUE(first - t <= 10);
}

void test_own_frames_do_not_block_a_send(void) {
    SteamiRadio radio(board);
    listening(radio);
    advance(radio, 1000);
    const uint32_t t = millis();
    std::vector<uint32_t> times;
    for (uint32_t k = t; k < t + 2000; k += 50) {
        times.push_back(k);
    }
    hearAt(times, framesOf(0, SENDER, 1, 0, text("echo"))[0], OWN_MAC);
    const uint32_t first = firstFrameTime(radio);
    clockHook() = nullptr;
    TEST_ASSERT_TRUE(first - t <= 10);
}

void test_reply_right_after_receive(void) {
    // The client sends 3 rounds; the server answers as soon as it has the message. The answer
    // waits for the client to finish, then goes out.
    SteamiRadio radio(board);
    listening(radio);  // this is the server
    const Bytes client = framesOf(0, SENDER, 5, 0, text("REQ"))[0];
    std::vector<uint32_t> times;
    for (int i = 0; i < 3; i++) {
        times.push_back(millis() + 10 + 200 * i);  // the 3 rounds of the client
    }
    hearAt(times, client);
    Got message{false, 0, "", "", ""};
    const uint32_t limit = times[0] + 2000;
    while (!message.some && millis() < limit) {
        message = receive(radio);
        advance(radio, 10);
    }
    TEST_ASSERT_TRUE(message.some);
    TEST_ASSERT_EQUAL_STRING("REQ", message.value.c_str());
    const uint32_t first = firstFrameTime(radio, "RSP");  // at once, no delay chosen
    clockHook() = nullptr;
    TEST_ASSERT_TRUE(first >= times.back() + 300);  // the client had finished sending
}

// --------------------------------------------------
// Advertising while the others send messages
// --------------------------------------------------

/// Another board sends `frames` from `start`: 200 ms each, one advertisement every 40 ms. Returns
/// the end.
uint32_t onAir(const std::vector<Bytes>& frames, uint32_t start, uint32_t rounds = 3) {
    const uint32_t end = start + rounds * static_cast<uint32_t>(frames.size()) * 200;
    clockHook() = [frames, start, end]() {
        const uint32_t now = millis();
        if (now >= start && now < end && (now - start) % 40 == 0) {
            BLE.hear(OTHER, -50, frames[(now - start) / 200 % frames.size()]);
        }
    };
    return end;
}

/// Advertising and listening in turn, at the start of a listening turn.
void alternating(SteamiRadio& radio) {
    radio.advertise("STeaMi-S", 7);
    radio.listen();
    while (!BLE.scanning) {
        advance(radio, 1);
    }
}

const std::string LONG_TEXT(60, '0');

void test_listens_to_the_end_of_a_message(void) {
    // The turns of 300 ms would miss a part of the frames: the board stops advertising from the
    // first frame heard, until the air is quiet.
    SteamiRadio radio(board);
    alternating(radio);
    const uint32_t end = onAir(framesOf(0, SENDER, 1, 0, text(LONG_TEXT.c_str())), millis() + 250);
    advance(radio, 260);
    while (millis() < end) {
        TEST_ASSERT_FALSE(BLE.advertising);
        advance(radio, 1);
    }
    advance(radio, 700);
    TEST_ASSERT_EQUAL(0, BLE.refused);
    bool advertised = false;
    bool listened = false;
    for (int i = 0; i < 20; i++) {
        advance(radio, 50);
        advertised = advertised || BLE.advertising;
        listened = listened || BLE.scanning;
    }
    TEST_ASSERT_TRUE(advertised);  // both turns are back
    TEST_ASSERT_TRUE(listened);
}

void test_reply_of_an_advertising_board_waits_for_the_end(void) {
    SteamiRadio radio(board);
    alternating(radio);
    const uint32_t end = onAir(framesOf(0, SENDER, 1, 0, text(LONG_TEXT.c_str())), millis() + 10);
    while (!receive(radio).some) {
        advance(radio, 10);
        TEST_ASSERT_TRUE(millis() < end);
    }
    TEST_ASSERT_TRUE(millis() < end - 1000);  // the other board still repeats its frames
    advance(radio, 100);
    TEST_ASSERT_TRUE(radio.send("back"));
    const Bytes back = framesOf(0, OWN, 0, 0, text("back"))[0];
    uint32_t first = 0;
    for (const FakeBleCall& c : advertised()) {
        if (c.frame == back) {
            first = c.at;
            break;
        }
    }
    TEST_ASSERT_TRUE(first >= end - 40 + 300);
    TEST_ASSERT_TRUE(first <= end + 350);
}

void test_advertises_even_when_the_others_never_stop(void) {
    SteamiRadio radio(board);
    alternating(radio);
    onAir(framesOf(0, SENDER, 1, 0, text("x")), millis(), 100);
    int longest = 0;
    int silent = 0;
    for (int i = 0; i < 12000; i++) {
        advance(radio, 1);
        silent = BLE.advertising ? 0 : silent + 1;
        longest = silent > longest ? silent : longest;
    }
    TEST_ASSERT_TRUE(longest >= 3000);
    TEST_ASSERT_TRUE(longest <= 4000);
}

void test_a_message_keeps_its_board_in_the_list(void) {
    SteamiRadio radio(board);
    listening(radio);
    const Bytes seven = int8(7);
    BLE.hear(OTHER, -60, frame("KA", &seven));
    TEST_ASSERT_TRUE(radio.received("KA"));
    advance(radio, 2500);
    hearMessage(SENDER, 1, 0, text("hi"));
    advance(radio, 2500);
    TEST_ASSERT_TRUE(radio.heard("KA"));
    TEST_ASSERT_EQUAL(7, radio.value("KA"));
    TEST_ASSERT_EQUAL(-50, radio.rssi("KA"));
    TEST_ASSERT_FALSE(radio.received("KA"));  // no new value came
    advance(radio, 600);
    TEST_ASSERT_FALSE(radio.heard("KA"));
}

void test_sending_does_not_age_the_others(void) {
    // The board hears nothing while it sends: this time does not count.
    SteamiRadio radio(board);
    listening(radio);
    const Bytes seven = int8(7);
    BLE.hear(OTHER, -60, frame("KA", &seven));
    radio.update();
    TEST_ASSERT_TRUE(radio.send(std::string(120, '0').c_str()));  // 6 frames, 3 rounds: 3.6 s
    TEST_ASSERT_TRUE(radio.heard("KA"));
    advance(radio, 3100);
    TEST_ASSERT_FALSE(radio.heard("KA"));
}

// --------------------------------------------------
// Sniff mode (raw kit frames)
// --------------------------------------------------

Bytes rawOf(uint8_t group, uint16_t sender, uint8_t msgid, uint8_t kind, const Bytes& body) {
    const Bytes frameAd = framesOf(group, sender, msgid, kind, body)[0];
    return Bytes(frameAd.begin() + 2, frameAd.end());
}

void test_sniff_hears_all_groups_without_dedup(void) {
    SteamiRadio radio(board);
    radio.setGroup(5);
    SteamiRadioFrame got;
    TEST_ASSERT_FALSE(radio.receiveFrame(got));
    radio.sniff(true);
    TEST_ASSERT_TRUE(BLE.scanning);

    const Bytes raw0 = rawOf(0, SENDER, 1, 0, text("hi"));
    const Bytes raw7 = rawOf(7, SENDER2, 2, 0, text("yo"));
    const Bytes raw255 = rawOf(255, SENDER, 3, 0, Bytes{});

    TEST_ASSERT_TRUE(BLE.hear(OTHER, -55, ad(raw0)));
    TEST_ASSERT_TRUE(BLE.hear(OTHER, -58, ad(raw0)));  // duplicate: kept as-is
    TEST_ASSERT_TRUE(BLE.hear(THIRD, -62, ad(raw7)));
    TEST_ASSERT_TRUE(BLE.hear(OTHER, -70, ad(raw255)));

    TEST_ASSERT_TRUE(radio.receiveFrame(got));
    TEST_ASSERT_EQUAL(raw0.size(), got.length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(raw0.data(), got.data, raw0.size());
    TEST_ASSERT_EQUAL(-55, got.rssi);

    TEST_ASSERT_TRUE(radio.receiveFrame(got));
    TEST_ASSERT_EQUAL(raw0.size(), got.length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(raw0.data(), got.data, raw0.size());
    TEST_ASSERT_EQUAL(-58, got.rssi);

    TEST_ASSERT_TRUE(radio.receiveFrame(got));
    TEST_ASSERT_EQUAL(raw7.size(), got.length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(raw7.data(), got.data, raw7.size());
    TEST_ASSERT_EQUAL(-62, got.rssi);

    TEST_ASSERT_TRUE(radio.receiveFrame(got));
    TEST_ASSERT_EQUAL(raw255.size(), got.length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(raw255.data(), got.data, raw255.size());
    TEST_ASSERT_EQUAL(-70, got.rssi);

    TEST_ASSERT_FALSE(radio.receiveFrame(got));
    expectNone(radio);
}

void test_sniff_ignores_non_kit_and_own_frames(void) {
    SteamiRadio radio(board);
    radio.sniff(true);

    const Bytes one{0x03};
    const Bytes two{0x03, 0x00};
    const Bytes txt{0x02, 'h', 'e', 'l', 'l', 'o'};
    const Bytes otherMfg{0x04, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06};
    TEST_ASSERT_TRUE(BLE.hear(OTHER, -50, frame("STeaMi-A", &one)));
    TEST_ASSERT_TRUE(BLE.hear(OTHER, -50, frame("STeaMi-A", &two)));
    TEST_ASSERT_TRUE(BLE.hear(OTHER, -50, frame("STeaMi-A", &txt)));
    TEST_ASSERT_TRUE(BLE.hear(OTHER, -50, ad(otherMfg)));
    TEST_ASSERT_TRUE(BLE.hear(OTHER, -50, frame("Phone")));

    const Bytes raw = rawOf(0, SENDER, 1, 0, text("ok"));
    TEST_ASSERT_TRUE(BLE.hear(OWN_MAC, -40, ad(raw)));  // own MAC ignored

    SteamiRadioFrame got;
    TEST_ASSERT_FALSE(radio.receiveFrame(got));
    TEST_ASSERT_EQUAL(0, (int)list(radio).size());

    TEST_ASSERT_TRUE(BLE.hear(OTHER, -48, ad(raw)));
    TEST_ASSERT_TRUE(radio.receiveFrame(got));
    TEST_ASSERT_EQUAL(raw.size(), got.length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(raw.data(), got.data, raw.size());
    TEST_ASSERT_EQUAL(-48, got.rssi);
}

void test_sniff_stops_advertising_and_blocks_emission(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_TRUE(radio.advertise("STeaMi-S", 42));
    TEST_ASSERT_TRUE(BLE.advertising);

    radio.sniff(true);
    TEST_ASSERT_FALSE(BLE.advertising);
    TEST_ASSERT_TRUE(BLE.scanning);

    const int before = advertiseStarts();
    TEST_ASSERT_FALSE(radio.advertise("STeaMi-S", 99));
    TEST_ASSERT_FALSE(radio.send("secret"));
    TEST_ASSERT_FALSE(radio.sendValue("x", 1));
    advance(radio, 2000);
    TEST_ASSERT_EQUAL(before, advertiseStarts());
    TEST_ASSERT_FALSE(BLE.advertising);
    TEST_ASSERT_TRUE(BLE.scanning);
}

void test_sniff_false_returns_to_normal_mode(void) {
    SteamiRadio radio(board);
    TEST_ASSERT_TRUE(radio.advertise("STeaMi-S", 7));
    radio.listen();
    radio.sniff(true);
    TEST_ASSERT_FALSE(BLE.advertising);
    TEST_ASSERT_TRUE(BLE.scanning);

    radio.sniff(false);
    advance(radio, 1000);
    TEST_ASSERT_TRUE(BLE.advertising || BLE.scanning);
    for (int i = 0; i < 40 && !BLE.scanning; i++) {
        advance(radio, 25);
    }
    TEST_ASSERT_TRUE(BLE.scanning);
    const Bytes raw = rawOf(0, SENDER, 9, 0, text("back"));
    TEST_ASSERT_TRUE(BLE.hear(OTHER, -50, ad(raw)));
    SteamiRadioFrame f;
    TEST_ASSERT_FALSE(radio.receiveFrame(f));
    const Got m = receive(radio);
    TEST_ASSERT_TRUE(m.some);
    TEST_ASSERT_EQUAL_STRING("back", m.value.c_str());
    TEST_ASSERT_EQUAL_STRING("1234", m.sender.c_str());
}

void test_sniff_false_stops_when_idle_before(void) {
    SteamiRadio radio(board);
    radio.sniff(true);
    TEST_ASSERT_TRUE(BLE.scanning);
    radio.sniff(false);
    advance(radio, 600);
    TEST_ASSERT_FALSE(BLE.scanning);
    TEST_ASSERT_FALSE(BLE.advertising);
}

void test_sniff_queue_overflow_drops_oldest(void) {
    SteamiRadio radio(board);
    radio.sniff(true);
    std::vector<Bytes> sent;
    for (int i = 0; i < 20; i++) {
        const Bytes raw = rawOf(0, SENDER, static_cast<uint8_t>(i), 0, text("x"));
        sent.push_back(raw);
        TEST_ASSERT_TRUE(BLE.hear(OTHER, -50 - i, ad(raw)));
    }
    SteamiRadioFrame got;
    for (int i = 4; i < 20; i++) {
        TEST_ASSERT_TRUE(radio.receiveFrame(got));
        TEST_ASSERT_EQUAL(sent[i].size(), got.length);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(sent[i].data(), got.data, sent[i].size());
        TEST_ASSERT_EQUAL(-50 - i, got.rssi);
    }
    TEST_ASSERT_FALSE(radio.receiveFrame(got));
}

void test_sniff_idempotent_and_end_clears(void) {
    SteamiRadio radio(board);
    radio.sniff(true);
    const Bytes raw = rawOf(0, SENDER, 1, 0, text("a"));
    TEST_ASSERT_TRUE(BLE.hear(OTHER, -50, ad(raw)));
    radio.sniff(true);  // idempotent: keeps queued frame
    SteamiRadioFrame got;
    TEST_ASSERT_TRUE(radio.receiveFrame(got));
    TEST_ASSERT_EQUAL(-50, got.rssi);

    TEST_ASSERT_TRUE(BLE.hear(OTHER, -50, ad(raw)));
    radio.end();
    TEST_ASSERT_FALSE(radio.receiveFrame(got));
}

void test_sniff_without_radio(void) {
    SteamiBoard local(Wire, SteamiBoardPins::steami());
    local.setLogger(capture);
    BLE.failBegin = true;
    SteamiRadio radio(local);
    radio.sniff(true);
    SteamiRadioFrame got;
    TEST_ASSERT_FALSE(radio.receiveFrame(got));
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
    RUN_TEST(test_turns_are_short_and_drawn_at_random);
    RUN_TEST(test_turns_of_the_board_last_100_to_355_ms);
    RUN_TEST(test_sniffing_with_a_frame_keeps_the_long_scans);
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
    RUN_TEST(test_send_mutes_listening);
    RUN_TEST(test_send_several_frames_in_order_and_rounds);
    RUN_TEST(test_send_resumes_state_advertising_and_listening);
    RUN_TEST(test_send_value_kinds);
    RUN_TEST(test_send_value_integer_types);
    RUN_TEST(test_unsigned_integers_above_the_signed_range_are_refused);
    RUN_TEST(test_a_null_text_is_refused);
    RUN_TEST(test_msgid_increments_and_wraps);
    RUN_TEST(test_msgid_random_start);
    RUN_TEST(test_sender_is_the_name_of_the_board);
    RUN_TEST(test_send_too_long);
    RUN_TEST(test_too_long_does_not_use_a_message_number);
    RUN_TEST(test_send_refuses_a_text_that_is_not_utf8);
    RUN_TEST(test_send_without_the_radio_does_nothing);
    RUN_TEST(test_send_starts_listening_by_itself);
    RUN_TEST(test_listen_false_is_honoured_by_send);
    RUN_TEST(test_set_group_starts_listening);
    RUN_TEST(test_receive_without_listen_hears_messages);
    RUN_TEST(test_send_without_listen_waits_for_quiet_air);
    RUN_TEST(test_first_message_listens_for_the_quiet_time);
    RUN_TEST(test_set_group_then_send_listens_for_the_quiet_time);
    RUN_TEST(test_receive_then_send_listens_for_the_quiet_time);
    RUN_TEST(test_explicit_listen_then_send_does_not_wait);
    RUN_TEST(test_first_message_hears_a_board_during_that_time);
    RUN_TEST(test_message_while_already_listening_and_quiet_is_immediate);
    RUN_TEST(test_send_value_bool_is_an_int);
    RUN_TEST(test_send_value_refuses_nan_and_inf);
    RUN_TEST(test_non_finite_float_heard_is_dropped);
    RUN_TEST(test_send_reports_a_frame_the_stack_never_took);
    RUN_TEST(test_set_group_goes_into_the_frames);
    RUN_TEST(test_other_groups_do_not_fill_the_reassembler);
    RUN_TEST(test_group_filter);
    RUN_TEST(test_receive_before_anything_is_none);
    RUN_TEST(test_receive_fifo_order);
    RUN_TEST(test_receive_value_kinds);
    RUN_TEST(test_sender_is_hex_with_leading_zeros);
    RUN_TEST(test_queue_overflow_drops_the_oldest);
    RUN_TEST(test_interleaved_senders_are_both_reassembled);
    RUN_TEST(test_frames_out_of_order);
    RUN_TEST(test_repeated_rounds_give_one_message);
    RUN_TEST(test_reboot_same_msgid_comes_through_after_10_seconds);
    RUN_TEST(test_malformed_body_is_dropped);
    RUN_TEST(test_garbage_frames_do_not_crash);
    RUN_TEST(test_own_frames_are_ignored);
    RUN_TEST(test_state_and_messages_coexist);
    RUN_TEST(test_state_values_that_start_with_the_marker_stay_values);
    RUN_TEST(test_message_frame_alone_adds_no_device);
    RUN_TEST(test_scan_still_works_and_ignores_messages);
    RUN_TEST(test_activity_is_off_by_default);
    RUN_TEST(test_activity_send_icon_points_right_in_the_band);
    RUN_TEST(test_activity_receive_icon_points_left_with_a_dot_then_clears);
    RUN_TEST(test_activity_band_is_all_that_is_touched);
    RUN_TEST(test_activity_leaves_the_title_alone);
    RUN_TEST(test_activity_icon_is_readable_on_a_128_px_screen);
    RUN_TEST(test_activity_icon_has_three_waves_on_a_240_px_screen);
    RUN_TEST(test_activity_off_forgets_the_screen);
    RUN_TEST(test_activity_a_send_clears_a_received_icon);
    RUN_TEST(test_activity_broken_screen_never_breaks_the_radio);
    RUN_TEST(test_activity_off_clears_a_shown_icon);
    RUN_TEST(test_activity_other_screen_clears_the_old_one);
    RUN_TEST(test_activity_end_clears_a_shown_icon);
    RUN_TEST(test_end_forgets_the_queue);
    RUN_TEST(test_end_forgets_a_half_received_message);
    RUN_TEST(test_activity_no_clear_when_no_icon_shown);
    RUN_TEST(test_radio_messages_example_keeps_the_receive_icon);
    RUN_TEST(test_radio_messages_example_never_shows_a_cut_value);
    RUN_TEST(test_send_waits_while_another_board_sends);
    RUN_TEST(test_send_is_immediate_when_quiet);
    RUN_TEST(test_send_wait_is_capped_at_3_seconds);
    RUN_TEST(test_state_frames_do_not_block_a_send);
    RUN_TEST(test_own_frames_do_not_block_a_send);
    RUN_TEST(test_reply_right_after_receive);
    RUN_TEST(test_listens_to_the_end_of_a_message);
    RUN_TEST(test_reply_of_an_advertising_board_waits_for_the_end);
    RUN_TEST(test_advertises_even_when_the_others_never_stop);
    RUN_TEST(test_a_message_keeps_its_board_in_the_list);
    RUN_TEST(test_sending_does_not_age_the_others);
    RUN_TEST(test_sniff_hears_all_groups_without_dedup);
    RUN_TEST(test_sniff_ignores_non_kit_and_own_frames);
    RUN_TEST(test_sniff_stops_advertising_and_blocks_emission);
    RUN_TEST(test_sniff_false_returns_to_normal_mode);
    RUN_TEST(test_sniff_false_stops_when_idle_before);
    RUN_TEST(test_sniff_queue_overflow_drops_oldest);
    RUN_TEST(test_sniff_idempotent_and_end_clears);
    RUN_TEST(test_sniff_without_radio);
    return UNITY_END();
}
