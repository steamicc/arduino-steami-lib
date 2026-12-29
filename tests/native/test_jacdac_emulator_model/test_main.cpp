// SPDX-License-Identifier: GPL-3.0-or-later
// Jacdac module model, ported from test_jacdac_model_mock.py (micropython-steami-lib).

#include <unity.h>

#include "../../jacdac_emulator/ModuleModel.cpp"

static const std::array<uint8_t, 8> ID = {1, 2, 3, 4, 5, 6, 7, 8};

void setUp() {}
void tearDown() {}

static ModuleModel make(const char* kind) {
    return ModuleModel(ID, *findKind(kind));
}

static std::vector<OutPacket> send(ModuleModel& m, uint8_t flags, uint8_t index, uint16_t command,
                                   const Bytes& payload = Bytes(), uint16_t crc = 0) {
    return m.handle(flags, ID.data(), index, command, payload.data(), payload.size(), crc);
}

// The values read on the kit A (steamicc/micropython-steami-lib#831), as in the MicroPython table.
static void test_kinds_match_the_micropython_table() {
    const char* names[] = {"keycap", "rotary", "slider", "light", "magnet", "ring"};
    const uint32_t products[] = {926152985,  984959466,  1054684252,
                                 1017391393, 1018441315, 924243657};
    const size_t nservices[] = {1, 2, 1, 1, 1, 1};
    for (int i = 0; i < 6; i++) {
        const KindInfo* k = findKind(names[i]);
        TEST_ASSERT_NOT_NULL(k);
        TEST_ASSERT_EQUAL_INT(i + 1, k->number);
        TEST_ASSERT_EQUAL_UINT32(products[i], k->product);
        TEST_ASSERT_EQUAL_UINT(nservices[i], k->services.size());
        ModuleModel m(ID, *k);
        Bytes p = {static_cast<uint8_t>(products[i]), static_cast<uint8_t>(products[i] >> 8),
                   static_cast<uint8_t>(products[i] >> 16),
                   static_cast<uint8_t>(products[i] >> 24)};
        TEST_ASSERT_TRUE(p == m.registers.at({0, 0x181}));
    }
    TEST_ASSERT_NULL(findKind("nope"));
    TEST_ASSERT_EQUAL_HEX32(0x10FA29C9, findKind("rotary")->services[0]);
    TEST_ASSERT_EQUAL_HEX32(0x1473A263, findKind("rotary")->services[1]);
    TEST_ASSERT_EQUAL_HEX32(0x1F274746, findKind("slider")->services[0]);
    TEST_ASSERT_EQUAL_HEX32(0x17DC9A1C, findKind("light")->services[0]);
    TEST_ASSERT_EQUAL_HEX32(0x12FE180F, findKind("magnet")->services[0]);
    TEST_ASSERT_EQUAL_HEX32(0x1609D4F0, findKind("ring")->services[0]);
    ModuleModel ring = make("ring");
    TEST_ASSERT_TRUE((Bytes{0x08, 0x00}) == ring.registers.at({1, 0x182}));
    TEST_ASSERT_TRUE((Bytes{0x64}) == ring.registers.at({1, 0x001}));
    TEST_ASSERT_TRUE(Bytes(24, 0) == ring.registers.at({1, 0x002}));
    TEST_ASSERT_TRUE((Bytes{0x4B, 0x00}) == ring.registers.at({1, 0x007}));  // 75 mA
    TEST_ASSERT_TRUE((Bytes{0x02}) == ring.registers.at({1, 0x107}));
    ModuleModel rotary = make("rotary");
    TEST_ASSERT_TRUE((Bytes{0, 0, 0, 0}) == rotary.registers.at({1, 0x101}));
    TEST_ASSERT_TRUE((Bytes{0, 0}) == rotary.registers.at({2, 0x101}));
    TEST_ASSERT_TRUE((Bytes{0, 0}) == make("keycap").registers.at({1, 0x101}));
}

// As in devices/forward-education/*.json of microsoft/jacdac.
static void test_climate_action_kit_kinds_match_the_catalogue() {
    const char* names[] = {"moisture", "solar", "sonar"};
    const uint32_t products[] = {870361737, 1005257879, 926591985};
    const uint32_t classes[] = {0x1D4AA3B3, 0x17DC9A1C, 0x141A6B8A};
    for (int i = 0; i < 3; i++) {
        const KindInfo* k = findKind(names[i]);
        TEST_ASSERT_NOT_NULL(k);
        TEST_ASSERT_EQUAL_INT(14 + i, k->number);  // 7 to 13: the kit B, in MicroPython
        TEST_ASSERT_EQUAL_UINT32(products[i], k->product);
        TEST_ASSERT_EQUAL_UINT(1, k->services.size());
        TEST_ASSERT_EQUAL_HEX32(classes[i], k->services[0]);
    }
}

static void test_other_forward_education_kinds_match_the_catalogue() {
    const uint32_t button = 0x1473A263, encoder = 0x10FA29C9, reflected = 0x126C4CB2;
    const struct {
        const char* name;
        int number;  // as in MicroPython; 17 is its ultrasonic
        uint32_t product;
        std::vector<uint32_t> services;
    } expected[] = {{"dial", 18, 932148851, {encoder, button}},
                    {"touch", 19, 1064434129, {button}},
                    {"lights", 20, 1054009247, {0x1609D4F0}},
                    {"line", 21, 1000568338, {reflected, reflected, reflected}},
                    {"ph", 22, 931094303, {0x1E9778C5}}};
    for (const auto& e : expected) {
        const KindInfo* k = findKind(e.name);
        TEST_ASSERT_NOT_NULL_MESSAGE(k, e.name);
        TEST_ASSERT_EQUAL_INT(e.number, k->number);
        TEST_ASSERT_EQUAL_UINT32(e.product, k->product);
        TEST_ASSERT_TRUE_MESSAGE(e.services == k->services, e.name);
    }
}

// Read on the Servo module of the kit B, without a servo plugged in.
static void test_servo_matches_the_module() {
    const KindInfo* k = findKind("servo");
    TEST_ASSERT_NOT_NULL(k);
    TEST_ASSERT_EQUAL_INT(11, k->number);  // as in MicroPython
    TEST_ASSERT_EQUAL_HEX32(0x36BE6512, k->product);
    TEST_ASSERT_TRUE((std::vector<uint32_t>{0x12FC9103, 0x12FC9103}) == k->services);
}

static Bytes angle(double degrees) {  // i16.16
    const uint32_t raw = static_cast<uint32_t>(static_cast<int32_t>(degrees * 65536));
    return {static_cast<uint8_t>(raw), static_cast<uint8_t>(raw >> 8),
            static_cast<uint8_t>(raw >> 16), static_cast<uint8_t>(raw >> 24)};
}

static void test_servo_keeps_each_angle_within_its_limits() {
    const struct {
        double asked, kept;
    } expected[] = {{-30, 0}, {0, 0}, {90.5, 90.5}, {180, 180}, {181, 180}, {360, 180}};
    for (uint8_t output : {1, 2}) {
        ModuleModel m = make("servo");
        const uint8_t other = 3 - output;
        for (const auto& e : expected) {
            send(m, 0x01, output, 0x2002, angle(e.asked));
            TEST_ASSERT_TRUE(angle(e.kept) == send(m, 0x01, output, 0x1002)[0].payload);
            TEST_ASSERT_TRUE(angle(e.asked) == m.writes.back().payload);  // logged as it came
        }
        TEST_ASSERT_TRUE(angle(0) == m.registers.at({other, 0x002}));
    }
}

static void test_announce_payload_carries_the_restart_counter_and_services() {
    ModuleModel m = make("rotary");
    m.restarts = 3;
    Bytes want = {0x13, 0x03, 0x00, 0x00, 0xC9, 0x29, 0xFA, 0x10, 0x63, 0xA2, 0x73, 0x14};
    TEST_ASSERT_TRUE(want == m.announcePayload());
}

static void test_announce_payload_is_the_one_of_the_kit_light_sensor() {
    ModuleModel m = make("light");
    m.restarts = 15;
    Bytes want = {0x1F, 0x03, 0x00, 0x00, 0x1C, 0x9A, 0xDC, 0x17};
    TEST_ASSERT_TRUE(want == m.announcePayload());
}

static void test_climb_stops_at_15() {
    ModuleModel m = make("keycap");
    for (int i = 0; i < 20; i++)
        m.climb();
    TEST_ASSERT_EQUAL_INT(15, m.restarts);
    TEST_ASSERT_EQUAL_HEX8(0x1F, m.announcePayload()[0]);
}

static void test_frames_without_the_command_flag_are_ignored() {
    ModuleModel m = make("keycap");
    TEST_ASSERT_TRUE(send(m, 0x00, 1, 0x1101).empty());
    TEST_ASSERT_TRUE(send(m, 0x00, 1, 0x1555).empty());
    TEST_ASSERT_TRUE(m.commands.empty());
}

static void test_broadcast_is_dropped_without_the_aa_mark_and_ignored_with_it() {
    ModuleModel m = make("keycap");
    uint8_t plain[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    uint8_t marked[8] = {0, 0, 0, 0, 0xAA, 0xAA, 0xAA, 0xAA};
    TEST_ASSERT_TRUE(m.handle(0x05, plain, 0, 0x0000, nullptr, 0, 0).empty());
    TEST_ASSERT_TRUE(m.handle(0x05, marked, 0, 0x0000, nullptr, 0, 0).empty());
    TEST_ASSERT_TRUE(m.commands.empty());
    TEST_ASSERT_TRUE(m.writes.empty());
}

static void test_get_answers_the_register_and_mute_get_silences_it() {
    ModuleModel m = make("keycap");
    std::vector<OutPacket> out = send(m, 0x01, 1, 0x1101);
    TEST_ASSERT_EQUAL_UINT(1, out.size());
    TEST_ASSERT_EQUAL_UINT8(1, out[0].index);
    TEST_ASSERT_EQUAL_HEX16(0x1101, out[0].command);
    TEST_ASSERT_TRUE((Bytes{0, 0}) == out[0].payload);
    m.answersGets = false;
    TEST_ASSERT_TRUE(send(m, 0x01, 1, 0x1101).empty());
    // a mute get does not stop the acks of sets
    TEST_ASSERT_EQUAL_UINT(1, send(m, 0x03, 1, 0x2101, {1, 0}, 7).size());
}

static void test_set_records_the_write_and_acks_only_when_asked() {
    ModuleModel m = make("ring");
    std::vector<OutPacket> out = send(m, 0x03, 1, 0x2001, {0x10, 0x00}, 0xBEEF);
    TEST_ASSERT_EQUAL_UINT(1, out.size());
    TEST_ASSERT_EQUAL_HEX8(0x3F, out[0].index);
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, out[0].command);
    TEST_ASSERT_TRUE(out[0].payload.empty());
    TEST_ASSERT_TRUE((Bytes{0x10, 0x00}) == m.registers.at({1, 0x001}));
    TEST_ASSERT_TRUE(send(m, 0x01, 1, 0x2001, {0x20, 0x00}, 0xBEEF).empty());  // no ack flag
    m.acks = false;
    TEST_ASSERT_TRUE(send(m, 0x03, 1, 0x2001, {0x30, 0x00}, 0xBEEF).empty());
    TEST_ASSERT_EQUAL_UINT(3, m.writes.size());
    TEST_ASSERT_EQUAL_UINT8(1, m.writes[0].index);
    TEST_ASSERT_EQUAL_HEX16(0x001, m.writes[0].code);
    TEST_ASSERT_TRUE((Bytes{0x10, 0x00}) == m.writes[0].payload);
    TEST_ASSERT_TRUE((Bytes{0x20, 0x00}) == m.writes[1].payload);
    TEST_ASSERT_TRUE((Bytes{0x30, 0x00}) == m.writes[2].payload);
    m.resetRegisters();
    TEST_ASSERT_TRUE((Bytes{0x64}) == m.registers.at({1, 0x001}));
}

static void assertAnswers(const char* kind, uint8_t index, const std::map<uint16_t, Bytes>& want) {
    ModuleModel m = make(kind);
    std::map<uint16_t, Bytes> got;
    for (uint16_t reg = 1; reg < 0x190; reg++) {
        for (const OutPacket& p : send(m, 0x01, index, 0x1000 | reg))
            got[reg] = p.payload;
    }
    TEST_ASSERT_TRUE_MESSAGE(want == got, kind);
}

static void test_registers_are_those_the_kit_modules_answer() {
    const Bytes none = {0x00}, interval = {100, 0, 0, 0}, zero = {0, 0}, one = {0x01};
    const std::map<uint16_t, Bytes> button = {
        {0x003, none}, {0x004, interval}, {0x101, zero}, {0x180, none}};
    const std::map<uint16_t, Bytes> variant = {
        {0x003, none}, {0x004, interval}, {0x101, zero}, {0x107, one}};
    assertAnswers("keycap", 1, button);
    assertAnswers(
        "rotary", 1,
        {{0x003, none}, {0x004, interval}, {0x101, {0, 0, 0, 0}}, {0x180, {20, 0}}, {0x181, one}});
    assertAnswers("rotary", 2, button);
    assertAnswers("slider", 1, variant);
    assertAnswers("magnet", 1, variant);
    // The variant of the kit Light Sensor was not read.
    assertAnswers("light", 1, {{0x003, none}, {0x004, interval}, {0x101, zero}});
    // Not read: only the registers the specification requires.
    assertAnswers("ph", 1, {{0x003, none}, {0x004, interval}, {0x101, zero}});
    // Read on the Climate Action Kit, just powered: all but the Solar Sensor sleep.
    const Bytes four = {4, 0, 0, 0};
    assertAnswers("solar", 1, variant);
    assertAnswers("moisture", 1,
                  {{0x001, none},
                   {0x003, none},
                   {0x004, interval},
                   {0x101, zero},
                   {0x103, SLEEPING},
                   {0x107, {0x02}}});
    assertAnswers("sonar", 1,  // no reading while it sleeps
                  {{0x001, none},
                   {0x003, none},
                   {0x004, interval},
                   {0x103, SLEEPING},
                   {0x104, Bytes(4, 0)},
                   {0x105, four},
                   {0x106, four}});
    for (uint8_t index : {1, 2, 3})
        assertAnswers(
            "line", index,
            {{0x001, none}, {0x003, none}, {0x004, interval}, {0x101, zero}, {0x103, SLEEPING}});
    assertAnswers(
        "dial", 1,
        {{0x003, none}, {0x004, interval}, {0x101, {0, 0, 0, 0}}, {0x180, {20, 0}}, {0x181, one}});
    assertAnswers("dial", 2, button);
    assertAnswers("touch", 1, button);
    const std::map<const char*, uint8_t> brightness = {{"ring", 0x64}, {"lights", 0x0F}};
    for (const auto& ring : brightness)
        assertAnswers(ring.first, 1,
                      {{0x001, {ring.second}},
                       {0x002, Bytes(24, 0)},
                       {0x007, {0x4B, 0x00}},
                       {0x107, {0x02}},
                       {0x180, {ring.second}},
                       {0x182, {0x08, 0x00}}});
}

static void test_servo_registers() {
    for (uint8_t output : {1, 2})
        assertAnswers("servo", output,
                      {{0x001, {0x00}},
                       {0x002, Bytes(4, 0)},
                       {0x110, Bytes(4, 0)},
                       {0x111, {0x00, 0x00, 0xB4, 0x00}}});  // 180 degrees
}

// Read on the Breakout Board of the Climate Action Kit.
static void test_breakout_board_matches_the_board() {
    const KindInfo* k = findKind("breakout");
    TEST_ASSERT_NOT_NULL(k);
    TEST_ASSERT_EQUAL_INT(23, k->number);  // as in MicroPython
    TEST_ASSERT_EQUAL_UINT32(943529908, k->product);
    TEST_ASSERT_TRUE((std::vector<uint32_t>{0x12FC9103, 0x12FC9103, 0x12FC9103, 0x183FE656}) ==
                     k->services);
    for (uint8_t output : {1, 2, 3}) {
        assertAnswers(
            "breakout", output,
            {{0x001, {0x00}}, {0x002, Bytes(4, 0)}, {0x110, Bytes(4, 0)}, {0x111, angle(270)}});
        ModuleModel m = make("breakout");
        send(m, 0x01, output, 0x2002, angle(300));
        TEST_ASSERT_TRUE(angle(270) == m.registers.at({output, 0x002}));
    }
    assertAnswers("breakout", 4, {{0x001, {0x00}}});
}

static void test_ring_actual_brightness_follows_the_brightness() {
    for (const char* kind : {"ring", "lights"}) {
        ModuleModel m = make(kind);
        send(m, 0x01, 1, 0x2001, {0x1A});
        TEST_ASSERT_TRUE_MESSAGE((Bytes{0x1A}) == m.registers.at({1, 0x180}), kind);
    }
}

static void test_set_of_a_register_the_service_lacks_is_acked_and_dropped() {
    ModuleModel m = make("ring");
    TEST_ASSERT_EQUAL_UINT(1, send(m, 0x03, 1, 0x2003, {0xFF}, 0xBEEF).size());
    TEST_ASSERT_EQUAL_UINT(1, m.writes.size());
    TEST_ASSERT_TRUE(send(m, 0x01, 1, 0x1003).empty());
}

static void test_silent_module_answers_nothing() {
    ModuleModel m = make("ring");
    m.silent = true;
    TEST_ASSERT_TRUE(send(m, 0x01, 1, 0x1182).empty());
    TEST_ASSERT_TRUE(send(m, 0x03, 1, 0x2001, {1, 0}, 1).empty());
    TEST_ASSERT_TRUE(m.writes.empty());
    TEST_ASSERT_TRUE(m.commands.empty());
}

static void test_a_frame_for_another_device_is_ignored() {
    ModuleModel m = make("keycap");
    uint8_t other[8] = {9, 9, 9, 9, 9, 9, 9, 9};
    TEST_ASSERT_TRUE(m.handle(0x01, other, 1, 0x1101, nullptr, 0, 0).empty());
    TEST_ASSERT_TRUE(m.commands.empty());
}

// Any frame can ask for an acknowledgement, a command too: the light programs of a strip do.
static void test_a_command_is_acked_when_asked() {
    ModuleModel m = make("ring");
    TEST_ASSERT_TRUE(send(m, 0x01, 1, 0x0081, {0xD5, 0x00}).empty());
    std::vector<OutPacket> out = send(m, 0x03, 1, 0x0081, {0xD5, 0x00}, 0x1234);
    TEST_ASSERT_EQUAL_UINT(1, out.size());
    TEST_ASSERT_EQUAL_HEX8(0x3F, out[0].index);
    TEST_ASSERT_EQUAL_HEX16(0x1234, out[0].command);
    m.acks = false;
    TEST_ASSERT_TRUE(send(m, 0x03, 1, 0x0081, {0xD5, 0x00}).empty());
}

static void test_other_commands_are_logged() {
    ModuleModel m = make("keycap");
    TEST_ASSERT_TRUE(send(m, 0x01, 1, 0x1555).empty());  // get of an unknown register
    TEST_ASSERT_TRUE(send(m, 0x01, 1, 0x0080, {0xAB}).empty());
    TEST_ASSERT_EQUAL_UINT(2, m.commands.size());
    TEST_ASSERT_EQUAL_UINT8(1, m.commands[0].index);
    TEST_ASSERT_EQUAL_HEX16(0x1555, m.commands[0].code);
    TEST_ASSERT_TRUE(m.commands[0].payload.empty());
    TEST_ASSERT_EQUAL_HEX16(0x0080, m.commands[1].code);
    TEST_ASSERT_TRUE((Bytes{0xAB}) == m.commands[1].payload);
}

static void test_event_counter_runs_1_to_127_then_wraps_to_1() {
    ModuleModel m = make("keycap");
    std::vector<OutPacket> events;
    for (int i = 0; i < 128; i++)
        events.push_back(m.event(1, 1));
    TEST_ASSERT_EQUAL_UINT8(1, events[0].index);
    TEST_ASSERT_EQUAL_HEX16(0x8000 | 1 << 8 | 1, events[0].command);
    TEST_ASSERT_EQUAL_HEX16(0x8000 | 127 << 8 | 1, events[126].command);
    TEST_ASSERT_EQUAL_HEX16(0x8000 | 1 << 8 | 1, events[127].command);
    TEST_ASSERT_TRUE(events[0].payload.empty());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_kinds_match_the_micropython_table);
    RUN_TEST(test_climate_action_kit_kinds_match_the_catalogue);
    RUN_TEST(test_other_forward_education_kinds_match_the_catalogue);
    RUN_TEST(test_servo_matches_the_module);
    RUN_TEST(test_servo_registers);
    RUN_TEST(test_servo_keeps_each_angle_within_its_limits);
    RUN_TEST(test_announce_payload_carries_the_restart_counter_and_services);
    RUN_TEST(test_announce_payload_is_the_one_of_the_kit_light_sensor);
    RUN_TEST(test_climb_stops_at_15);
    RUN_TEST(test_frames_without_the_command_flag_are_ignored);
    RUN_TEST(test_broadcast_is_dropped_without_the_aa_mark_and_ignored_with_it);
    RUN_TEST(test_get_answers_the_register_and_mute_get_silences_it);
    RUN_TEST(test_set_records_the_write_and_acks_only_when_asked);
    RUN_TEST(test_registers_are_those_the_kit_modules_answer);
    RUN_TEST(test_ring_actual_brightness_follows_the_brightness);
    RUN_TEST(test_set_of_a_register_the_service_lacks_is_acked_and_dropped);
    RUN_TEST(test_silent_module_answers_nothing);
    RUN_TEST(test_a_frame_for_another_device_is_ignored);
    RUN_TEST(test_other_commands_are_logged);
    RUN_TEST(test_a_command_is_acked_when_asked);
    RUN_TEST(test_breakout_board_matches_the_board);
    RUN_TEST(test_event_counter_runs_1_to_127_then_wraps_to_1);
    return UNITY_END();
}
