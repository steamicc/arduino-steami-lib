// SPDX-License-Identifier: GPL-3.0-or-later
// The kit B modules of the Jacdac emulator, ported from the command core part of
// test_jacdac_emulator_kit_b_mock.py (micropython-steami-lib).

#include <unity.h>

#include "../../jacdac_emulator/EmulatorCore.cpp"
#include "../../jacdac_emulator/Json.cpp"
#include "../../jacdac_emulator/ModuleModel.cpp"

static const uint16_t READ = 0x1101, GET_STATUS = 0x1103, WAKE = 0x2001, STREAM = 0x2003;
static const Bytes IS_READY = {0, 0, 0, 0}, IS_WAKING = {1, 0, 0, 0}, IS_ASLEEP = {3, 0, 0, 0};

void setUp() {}
void tearDown() {}

static std::string run(Emulator& emu, const std::string& line, uint32_t now = 0) {
    std::string answer = emu.execute(line, now);
    TEST_ASSERT_TRUE_MESSAGE(answer.compare(0, 3, "OK ") == 0, answer.c_str());
    return answer.substr(3);
}

static std::string plug(Emulator& emu, const char* kind) {
    std::string answer = run(emu, std::string("plug ") + kind);
    return answer.substr(answer.find(": \"") + 3, 16);  // {"id": "<16 digits>"}
}

static bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

static std::array<uint8_t, 8> idOf(const std::string& hex) {
    std::array<uint8_t, 8> id{};
    for (int i = 0; i < 8; i++)
        id[i] = static_cast<uint8_t>(std::stoi(hex.substr(2 * i, 2), nullptr, 16));
    return id;
}

static void send(Emulator& emu, const std::string& ident, uint8_t index, uint16_t command,
                 uint32_t now, const Bytes& payload = Bytes()) {
    const std::array<uint8_t, 8> id = idOf(ident);
    const JacdacPacket packet = {0x01,    id.data(),      index,
                                 command, payload.data(), static_cast<uint8_t>(payload.size())};
    emu.receive(0x01, id.data(), {packet}, 0x1234, now);
}

// The answers to one packet of the board, without the announces and the acks.
static std::vector<Bytes> ask(Emulator& emu, const std::string& ident, uint8_t index,
                              uint16_t command, uint32_t now, const Bytes& payload = Bytes()) {
    send(emu, ident, index, command, now, payload);
    std::vector<Bytes> out;
    for (const DuePacket& p : emu.due(now)) {
        if (p.command == command && p.index == index)
            out.push_back(p.payload);
    }
    return out;
}

static void assertAnswer(const Bytes& want, const std::vector<Bytes>& got) {
    TEST_ASSERT_EQUAL_UINT(1, got.size());
    TEST_ASSERT_TRUE(want == got[0]);
}

static Bytes words(const std::vector<int32_t>& values) {
    Bytes out;
    for (int32_t v : values) {
        for (int i = 0; i < 4; i++)
            out.push_back((static_cast<uint32_t>(v) >> (8 * i)) & 0xFF);
    }
    return out;
}

static std::vector<DuePacket> events(Emulator& emu, uint32_t now) {
    std::vector<DuePacket> out;
    for (const DuePacket& p : emu.due(now)) {
        if (p.command & 0x8000)
            out.push_back(p);
    }
    return out;
}

static void test_services_and_product_read_on_the_kit() {
    const struct {
        const char* name;
        int number;  // as in MicroPython
        std::vector<uint32_t> services;
        uint32_t product;
    } expected[] = {{"env", 7, {0x1421BAC7, 0x16C810B8}, 0x3B86B4D2},
                    {"accelerometer", 8, {0x1F140409}, 0x3D771E1C},
                    {"relay", 9, {0x183FE656}, 0x317F1A95},
                    {"haptic", 10, {0x183FC4A2}, 0x31F09E86},
                    {"servo", 11, {0x12FC9103, 0x12FC9103}, 0x36BE6512},
                    {"strip", 12, {0x126F00E0}, 0x3D9D8AE4},
                    {"power", 13, {0x1FA4C95A}, 0x3C8BAEF1},
                    {"ultrasonic", 17, {0x141A6B8A}, 983895657}};  // from the catalogue
    for (const auto& e : expected) {
        const KindInfo* k = findKind(e.name);
        TEST_ASSERT_NOT_NULL_MESSAGE(k, e.name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(e.number, k->number, e.name);
        TEST_ASSERT_TRUE_MESSAGE(e.services == k->services, e.name);
        TEST_ASSERT_EQUAL_HEX32_MESSAGE(e.product, k->product, e.name);
    }
}

static void test_env_sensor_sleeps_until_it_is_woken() {
    Emulator emu;
    const std::string id = plug(emu, "env");
    assertAnswer(IS_ASLEEP, ask(emu, id, 1, GET_STATUS, 10));
    ask(emu, id, 1, WAKE, 20, {1});
    ask(emu, id, 2, WAKE, 20, {1});
    TEST_ASSERT_TRUE(ask(emu, id, 1, READ, 128).empty());
    assertAnswer(IS_WAKING, ask(emu, id, 1, GET_STATUS, 128));
    TEST_ASSERT_EQUAL_UINT(1, ask(emu, id, 2, READ, 129).size());  // humidity: 109 ms
    TEST_ASSERT_TRUE(ask(emu, id, 1, READ, 194).empty());
    TEST_ASSERT_EQUAL_UINT(1, ask(emu, id, 1, READ, 195).size());  // temperature: 175 ms
}

static void test_env_sensor_is_ready_only_once_a_reading_is_asked() {
    Emulator emu;
    const std::string id = plug(emu, "env");
    ask(emu, id, 1, WAKE, 0, {1});
    ask(emu, id, 2, WAKE, 0, {1});
    assertAnswer(IS_WAKING, ask(emu, id, 1, GET_STATUS, 4000));
    run(emu, "climate " + id + " -5.5 80", 4000);
    assertAnswer(words({-5632}), ask(emu, id, 1, READ, 4001));  // i22.10
    assertAnswer(IS_READY, ask(emu, id, 1, GET_STATUS, 4002));
    assertAnswer(IS_WAKING, ask(emu, id, 2, GET_STATUS, 4003));  // not asked yet
    assertAnswer(words({80 * 1024}), ask(emu, id, 2, READ, 4004));
    ask(emu, id, 1, WAKE, 4010, {0});
    ask(emu, id, 1, WAKE, 4020, {1});
    assertAnswer(IS_WAKING, ask(emu, id, 1, GET_STATUS, 8000));  // to ask again
}

static void test_a_streamed_reading_makes_the_env_sensor_ready() {
    Emulator emu;
    const std::string id = plug(emu, "env");
    ask(emu, id, 1, STREAM, 0, {2});
    assertAnswer(IS_WAKING, ask(emu, id, 1, GET_STATUS, 190));
    emu.due(204);
    assertAnswer(IS_READY, ask(emu, id, 1, GET_STATUS, 205));
}

static void test_a_reading_asked_wakes_the_accelerometer_and_answers_zeros_meanwhile() {
    Emulator emu;
    const std::string id = plug(emu, "accelerometer");
    assertAnswer(Bytes(12, 0), ask(emu, id, 1, READ, 10));
    assertAnswer(Bytes(12, 0), ask(emu, id, 1, READ, 86));
    // Flat, components up: the raw z of the module is +1.
    assertAnswer(words({0, 0, 1 << 20}), ask(emu, id, 1, READ, 87));
    assertAnswer(IS_READY, ask(emu, id, 1, GET_STATUS, 88));
    run(emu, "force " + id + " -1 0.5 0.25", 90);  // raw: y, -x, -z
    assertAnswer(words({1 << 19, 1 << 20, -(1 << 18)}), ask(emu, id, 1, READ, 91));
}

static void test_intensity_zero_puts_the_sensor_back_to_sleep() {
    Emulator emu;
    const std::string id = plug(emu, "accelerometer");
    ask(emu, id, 1, WAKE, 0, {1});
    assertAnswer(IS_READY, ask(emu, id, 1, GET_STATUS, 100));
    ask(emu, id, 1, WAKE, 110, {0});
    assertAnswer(IS_ASLEEP, ask(emu, id, 1, GET_STATUS, 120));
    assertAnswer(Bytes(12, 0), ask(emu, id, 1, READ, 121));
}

static void test_a_streaming_request_of_a_sleeping_sensor_sends_no_missing_reading() {
    Emulator emu;
    const std::string id = plug(emu, "env");
    ask(emu, id, 1, STREAM, 0, {3});
    std::vector<uint32_t> sent;
    for (uint32_t t = 1; t < 600; t++) {
        for (const DuePacket& p : emu.due(t)) {
            if (p.command == READ)
                sent.push_back(t);
        }
    }
    // The one due at 102 ms is skipped: awake at 175 ms only.
    TEST_ASSERT_TRUE((std::vector<uint32_t>{204, 306}) == sent);
}

static void test_sleep_ends_the_stream_and_the_sensor_can_wake_again() {
    for (const char* kind : {"accelerometer", "env"}) {
        Emulator emu;
        const std::string id = plug(emu, kind);
        ask(emu, id, 1, STREAM, 0, {9});
        emu.due(204);
        ask(emu, id, 1, WAKE, 210, {0});
        for (uint32_t t = 211; t < 700; t++) {
            for (const DuePacket& p : emu.due(t))
                TEST_ASSERT_NOT_EQUAL_MESSAGE(READ, p.command, kind);
        }
        assertAnswer(IS_ASLEEP, ask(emu, id, 1, GET_STATUS, 700));
        assertAnswer({0}, ask(emu, id, 1, 0x1003, 701));
        ask(emu, id, 1, WAKE, 710, {1});
        const std::vector<Bytes> reading = ask(emu, id, 1, READ, 1000);
        TEST_ASSERT_EQUAL_UINT(1, reading.size());
        TEST_ASSERT_TRUE_MESSAGE(Bytes(reading[0].size(), 0) != reading[0], kind);
    }
}

static void test_a_restart_puts_the_sensor_back_to_sleep_and_keeps_the_room() {
    Emulator emu;
    const std::string id = plug(emu, "env");
    run(emu, "climate " + id + " 30 80");
    ask(emu, id, 1, WAKE, 0, {1});
    emu.due(523);
    emu.due(1046);
    run(emu, "restart " + id, 1100);
    assertAnswer(IS_ASLEEP, ask(emu, id, 1, GET_STATUS, 1110));
    ask(emu, id, 1, WAKE, 1110, {1});
    assertAnswer(words({30 * 1024}), ask(emu, id, 1, READ, 1300));
}

static void test_gesture_sends_the_code_of_the_module_when_awake() {
    Emulator emu;
    const std::string id = plug(emu, "accelerometer");
    TEST_ASSERT_EQUAL_STRING("{\"told\": false}", run(emu, "gesture " + id + " shake", 5).c_str());
    TEST_ASSERT_TRUE(events(emu, 5).empty());  // asleep: told to nobody
    ask(emu, id, 1, WAKE, 10, {1});
    const char* names[] = {"tilt_left", "tilt_right", "tilt_down", "tilt_up",
                           "face_down", "face_up",    "freefall",  "3g",
                           "6g",        "8g",         "shake",     "2g"};
    uint32_t now = 200;
    uint8_t code = 0x81;
    for (const char* name : names) {
        TEST_ASSERT_EQUAL_STRING("{\"told\": true}",
                                 run(emu, "gesture " + id + " " + name, now).c_str());
        const std::vector<DuePacket> told = events(emu, now);
        TEST_ASSERT_EQUAL_UINT(1, told.size());
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(code++, told[0].command & 0xFF, name);
        emu.due(now + 150);  // the two other copies
        now += 200;
    }
}

static void test_one_wrong_argument_is_an_error_and_changes_nothing() {
    Emulator emu;
    const std::string env = plug(emu, "env"), acc = plug(emu, "accelerometer"),
                      relay = plug(emu, "relay");
    auto state = [&] {
        return run(emu, "state " + env) + run(emu, "state " + acc) + run(emu, "state " + relay);
    };
    const std::string before = state();
    for (const std::string& line :
         {"climate " + env + " 20", "climate " + env + " 20 101", "climate " + acc + " 20 40",
          "climate " + env + " nan 40", "climate " + env + " -41 40", "force " + acc + " 0 0",
          "force " + acc + " 0 0 nan", "force " + acc + " 0 0 9000", "force " + relay + " 0 0 1",
          "gesture " + acc + " jump", "gesture " + env + " shake", "power " + relay + " overload",
          "level " + relay + " 20", "distance " + env + " 20", "replug " + relay + " warm"})
        TEST_ASSERT_TRUE_MESSAGE(emu.execute(line, 0).compare(0, 4, "ERR ") == 0, line.c_str());
    TEST_ASSERT_EQUAL_STRING(before.c_str(), state().c_str());
}

static void test_relay_keeps_its_contact_and_haptic_logs_its_command() {
    Emulator emu;
    const std::string relay = plug(emu, "relay"), haptic = plug(emu, "haptic");
    assertAnswer({0}, ask(emu, relay, 1, 0x1001, 0));
    send(emu, relay, 1, 0x2001, 1, {1});
    assertAnswer({1}, ask(emu, relay, 1, 0x1001, 2));
    send(emu, haptic, 1, 0x0080, 3, {0x32, 0xFF});
    TEST_ASSERT_TRUE(contains(run(emu, "state " + haptic), "\"commands\": [[1, 128, \"32ff\"]]"));
}

static void test_power_status_is_told_by_an_event() {
    Emulator emu;
    const std::string id = plug(emu, "power");
    assertAnswer({1}, ask(emu, id, 1, 0x1181, 0));
    run(emu, "power " + id + " powering", 5);  // no change: no event
    TEST_ASSERT_TRUE(events(emu, 5).empty());
    run(emu, "power " + id + " overload", 10);
    for (uint32_t now : {10, 30, 130}) {  // the three copies carry the status
        const std::vector<DuePacket> told = events(emu, now);
        TEST_ASSERT_EQUAL_UINT(1, told.size());
        TEST_ASSERT_EQUAL_HEX8(0x03, told[0].command & 0xFF);
        TEST_ASSERT_TRUE((Bytes{2}) == told[0].payload);
    }
    assertAnswer({2}, ask(emu, id, 1, 0x1181, 131));
    TEST_ASSERT_EQUAL_STRING("ERR power takes disallowed, powering, overload, overprovision",
                             emu.execute("power " + id + " off", 140).c_str());
}

static void test_strip_keeps_the_pixels_shown_not_the_programs() {
    Emulator emu;
    const std::string id = plug(emu, "strip");
    send(emu, id, 1, 0x2081, 0, {3, 0});
    for (int i = 0; i < 40; i++)
        send(emu, id, 1, 0x0081, 0, {0xD0, 0xC0, 2, 1, 2, 3, 4, 5, 6, 0xD5, 0});
    std::string state = run(emu, "state " + id);
    TEST_ASSERT_TRUE(contains(state, "\"pixels\": \"010203040506010203\""));
    TEST_ASSERT_TRUE(contains(state, "\"shows\": 40"));
    TEST_ASSERT_TRUE(contains(state, "\"commands\": []"));
    send(emu, id, 1, 0x0081, 0, {0xD1, 5});
    state = run(emu, "state " + id);
    TEST_ASSERT_TRUE(contains(state, "\"commands\": [[1, 129, \"d105\"]]"));  // kept as is
    TEST_ASSERT_TRUE(contains(state, "\"shows\": 40"));
}

static void test_any_other_strip_program_is_kept_and_draws_nothing() {
    const std::vector<Bytes> programs = {
        {},
        {0xD0, 0xC0},
        {0xD0, 0xC0, 0, 0xD5, 0},           // no colour
        {0xD0, 0xC0, 2, 1, 2, 3, 0xD5, 0},  // a colour is missing
        {0xD0, 0xC0, 1, 1, 2, 3, 0xD5},     // no duration
        {0xD0, 0xC0, 1, 1, 2, 3, 0xD5, 0, 0xD0, 0xC0, 1, 4, 5, 6, 0xD5, 0},
    };
    for (const Bytes& program : programs) {
        Emulator emu;
        const std::string id = plug(emu, "strip");
        send(emu, id, 1, 0x0081, 0, program);
        const std::string state = run(emu, "state " + id);
        TEST_ASSERT_TRUE(contains(state, "\"shows\": 0"));
        TEST_ASSERT_TRUE(contains(state, "\"commands\": [[1, 129, "));
    }
}

static void test_a_short_or_a_huge_strip_length_does_not_stop_the_emulator() {
    const Bytes red = {0xD0, 0xC0, 1, 9, 0, 0, 0xD5, 0};
    Emulator emu;
    const std::string id = plug(emu, "strip");
    send(emu, id, 1, 0x2081, 0, {2});
    send(emu, id, 1, 0x0081, 0, red);
    TEST_ASSERT_TRUE(contains(run(emu, "state " + id), "\"pixels\": \"090000090000\""));
    send(emu, id, 1, 0x2081, 0, {0xFF, 0xFF});  // 196 KB of colours: more than the board has
    send(emu, id, 1, 0x0081, 0, red);
    TEST_ASSERT_EQUAL_UINT(3 * MAX_STRIP_PIXELS, emu.slots.at(idOf(id)).model.pixels.size());
    send(emu, id, 1, 0x2081, 0, Bytes());
    send(emu, id, 1, 0x0081, 0, red);
    TEST_ASSERT_TRUE(contains(run(emu, "state " + id), "\"pixels\": \"\""));
}

static void test_strip_actual_brightness_follows_the_brightness() {
    Emulator emu;
    const std::string id = plug(emu, "strip");
    assertAnswer({15}, ask(emu, id, 1, 0x1180, 0));
    send(emu, id, 1, 0x2001, 1, {40});
    assertAnswer({40}, ask(emu, id, 1, 0x1180, 2));
}

static void test_restarted_strip_is_dark() {
    Emulator emu;
    const std::string id = plug(emu, "strip");
    send(emu, id, 1, 0x0081, 0, {0xD0, 0xC0, 1, 9, 9, 9, 0xD5, 0});
    emu.due(0);
    emu.due(523);
    run(emu, "restart " + id, 600);
    TEST_ASSERT_TRUE(contains(run(emu, "state " + id, 600), "\"pixels\": \"\""));
}

static void test_cold_replug_starts_the_module_again() {
    Emulator emu;
    const std::string id = plug(emu, "relay");
    send(emu, id, 1, 0x2001, 0, {1});
    emu.due(0);
    emu.due(523);
    run(emu, "unplug " + id, 600);
    run(emu, "replug " + id + " cold", 700);
    const std::string state = run(emu, "state " + id, 700);
    TEST_ASSERT_TRUE(contains(state, "\"plugged\": true"));
    TEST_ASSERT_TRUE(contains(state, "\"1:001\": \"00\""));
    const std::vector<DuePacket>& out = emu.due(700);
    TEST_ASSERT_EQUAL_UINT(1, out.size());
    TEST_ASSERT_EQUAL_HEX16(0, out[0].command);
    TEST_ASSERT_EQUAL_UINT(1, out[0].payload[0] & 0x0F);  // the restart counter
}

static void test_ultrasonic_sleeps_and_keeps_its_distance_after_a_cold_replug() {
    Emulator emu;
    const std::string id = plug(emu, "ultrasonic");
    run(emu, "distance " + id + " 87.5", 0);
    assertAnswer(words({0}), ask(emu, id, 1, READ, 10));
    assertAnswer(words({57344}), ask(emu, id, 1, READ, 110));  // u16.16 metres
    run(emu, "distance " + id + " 100", 120);
    assertAnswer(words({65536}), ask(emu, id, 1, READ, 121));
    run(emu, "unplug " + id, 600);
    run(emu, "replug " + id + " cold", 700);
    assertAnswer(IS_ASLEEP, ask(emu, id, 1, GET_STATUS, 701));
    ask(emu, id, 1, WAKE, 710, {1});
    assertAnswer(words({65536}), ask(emu, id, 1, READ, 810));
}

static void test_moisture_asleep_answers_zero_then_its_level() {
    Emulator emu;
    const std::string id = plug(emu, "moisture");
    run(emu, "level " + id + " 100", 0);
    assertAnswer(IS_ASLEEP, ask(emu, id, 1, GET_STATUS, 5));
    assertAnswer({0, 0}, ask(emu, id, 1, READ, 10));  // and this wakes it
    assertAnswer(IS_WAKING, ask(emu, id, 1, GET_STATUS, 109));
    assertAnswer({0xFF, 0xFF}, ask(emu, id, 1, READ, 110));
    run(emu, "level " + id + " 50", 120);
    assertAnswer({0x00, 0x80}, ask(emu, id, 1, READ, 121));
}

static void test_sonar_asleep_gives_no_reading_then_centimetres() {
    Emulator emu;
    const std::string id = plug(emu, "sonar");
    run(emu, "distance " + id + " 50", 0);
    TEST_ASSERT_TRUE(ask(emu, id, 1, READ, 10).empty());
    assertAnswer(words({32768}), ask(emu, id, 1, READ, 110));  // u16.16 metres
    run(emu, "distance " + id + " 400", 120);
    assertAnswer(words({4 * 65536}), ask(emu, id, 1, READ, 121));
}

// Read on the kit: 0 or 100 %, nothing in between.
static void test_line_tells_dark_or_bright_only() {
    Emulator emu;
    const std::string id = plug(emu, "line");
    run(emu, "line " + id + " 49 50 100", 0);
    for (uint8_t spot : {1, 2, 3})
        assertAnswer({0, 0}, ask(emu, id, spot, READ, 10));
    const Bytes dark = {0, 0}, bright = {0xFF, 0xFF};
    assertAnswer(dark, ask(emu, id, 1, READ, 110));
    assertAnswer(bright, ask(emu, id, 2, READ, 110));
    assertAnswer(bright, ask(emu, id, 3, READ, 110));
}

// Asleep again and not announced yet, the Ultrasonic Sensor answers 0 to a reading.
static void test_restarted_ultrasonic_answers_zero_before_its_delayed_announce() {
    Emulator emu;
    const std::string id = plug(emu, "ultrasonic");
    run(emu, "distance " + id + " 87.5", 0);
    emu.due(0);
    ask(emu, id, 1, WAKE, 10, {1});
    assertAnswer(words({57344}), ask(emu, id, 1, READ, 200));
    emu.due(523);
    run(emu, "restart " + id + " 400", 600);
    assertAnswer(IS_ASLEEP, ask(emu, id, 1, GET_STATUS, 650));
    assertAnswer(words({0}), ask(emu, id, 1, READ, 651));
    assertAnswer(words({57344}), ask(emu, id, 1, READ, 800));  // the reading woke it
    for (const DuePacket& p : emu.due(999))
        TEST_ASSERT_NOT_EQUAL_HEX16(0, p.command);
    const std::vector<DuePacket>& out = emu.due(1000);
    TEST_ASSERT_EQUAL_UINT(1, out.size());
    TEST_ASSERT_EQUAL_HEX16(0, out[0].command);
    TEST_ASSERT_EQUAL_UINT(1, out[0].payload[0] & 0x0F);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_services_and_product_read_on_the_kit);
    RUN_TEST(test_env_sensor_sleeps_until_it_is_woken);
    RUN_TEST(test_env_sensor_is_ready_only_once_a_reading_is_asked);
    RUN_TEST(test_a_streamed_reading_makes_the_env_sensor_ready);
    RUN_TEST(test_a_reading_asked_wakes_the_accelerometer_and_answers_zeros_meanwhile);
    RUN_TEST(test_intensity_zero_puts_the_sensor_back_to_sleep);
    RUN_TEST(test_a_streaming_request_of_a_sleeping_sensor_sends_no_missing_reading);
    RUN_TEST(test_sleep_ends_the_stream_and_the_sensor_can_wake_again);
    RUN_TEST(test_a_restart_puts_the_sensor_back_to_sleep_and_keeps_the_room);
    RUN_TEST(test_gesture_sends_the_code_of_the_module_when_awake);
    RUN_TEST(test_one_wrong_argument_is_an_error_and_changes_nothing);
    RUN_TEST(test_relay_keeps_its_contact_and_haptic_logs_its_command);
    RUN_TEST(test_power_status_is_told_by_an_event);
    RUN_TEST(test_strip_keeps_the_pixels_shown_not_the_programs);
    RUN_TEST(test_any_other_strip_program_is_kept_and_draws_nothing);
    RUN_TEST(test_a_short_or_a_huge_strip_length_does_not_stop_the_emulator);
    RUN_TEST(test_strip_actual_brightness_follows_the_brightness);
    RUN_TEST(test_restarted_strip_is_dark);
    RUN_TEST(test_cold_replug_starts_the_module_again);
    RUN_TEST(test_ultrasonic_sleeps_and_keeps_its_distance_after_a_cold_replug);
    RUN_TEST(test_moisture_asleep_answers_zero_then_its_level);
    RUN_TEST(test_sonar_asleep_gives_no_reading_then_centimetres);
    RUN_TEST(test_line_tells_dark_or_bright_only);
    RUN_TEST(test_restarted_ultrasonic_answers_zero_before_its_delayed_announce);
    return UNITY_END();
}
