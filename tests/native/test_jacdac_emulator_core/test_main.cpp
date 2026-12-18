// SPDX-License-Identifier: GPL-3.0-or-later
// Line reader, JSON writer and plugging commands of the Jacdac emulator, ported from
// test_jacdac_emulator_core_mock.py (micropython-steami-lib).

#include <unity.h>

#include "../../jacdac_emulator/EmulatorCore.cpp"
#include "../../jacdac_emulator/Json.cpp"
#include "../../jacdac_emulator/ModuleModel.cpp"

static const char* KEYCAP1 = "ee01000000000001";
static const char* KEYCAP2 = "ee01000000000002";

void setUp() {}
void tearDown() {}

static bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

// The JSON part of an "OK" answer.
static std::string run(Emulator& emu, const std::string& line, uint32_t now = 0) {
    std::string answer = emu.execute(line, now);
    TEST_ASSERT_TRUE_MESSAGE(answer.compare(0, 3, "OK ") == 0, answer.c_str());
    return answer.substr(3);
}

static std::string plug(Emulator& emu, const char* kind, uint32_t now = 0) {
    std::string answer = run(emu, std::string("plug ") + kind, now);
    // {"id": "<16 digits>"}
    return answer.substr(answer.find(": \"") + 3, 16);
}

static void assertErr(Emulator& emu, const std::string& line) {
    std::string answer = emu.execute(line, 0);
    TEST_ASSERT_TRUE_MESSAGE(answer.compare(0, 4, "ERR ") == 0, line.c_str());
}

static std::array<uint8_t, 8> idOf(const std::string& hex) {
    std::array<uint8_t, 8> id{};
    for (int i = 0; i < 8; i++)
        id[i] = static_cast<uint8_t>(std::stoi(hex.substr(2 * i, 2), nullptr, 16));
    return id;
}

// Line reader

static void test_reader_assembles_pieces_and_strips_cr() {
    LineReader reader;
    auto feed = [&](const char* s) { return reader.feed(s, strlen(s)); };
    TEST_ASSERT_EQUAL_UINT(0, feed("pl").size());
    auto lines = feed("ug keycap\r\n");
    TEST_ASSERT_EQUAL_UINT(1, lines.size());
    TEST_ASSERT_EQUAL_STRING("plug keycap", lines[0].c_str());
    lines = feed("a\nb\nc");
    TEST_ASSERT_EQUAL_UINT(2, lines.size());
    TEST_ASSERT_EQUAL_STRING("b", lines[1].c_str());
    lines = feed("\n");
    TEST_ASSERT_EQUAL_UINT(1, lines.size());
    TEST_ASSERT_EQUAL_STRING("c", lines[0].c_str());
}

static void test_reader_strips_cr() {
    LineReader reader;
    auto lines = reader.feed("hello\r\n", 7);
    TEST_ASSERT_EQUAL_UINT(1, lines.size());
    TEST_ASSERT_EQUAL_STRING("hello", lines[0].c_str());
}

static void test_reader_drops_ctrl_c() {
    LineReader reader;
    TEST_ASSERT_EQUAL_UINT(0, reader.feed("\x03\x03hel", 5).size());
    auto lines = reader.feed("lo\x03\n", 4);
    TEST_ASSERT_EQUAL_UINT(1, lines.size());
    TEST_ASSERT_EQUAL_STRING("hello", lines[0].c_str());
}

static void test_reader_keeps_a_partial_line() {
    LineReader reader;
    TEST_ASSERT_EQUAL_UINT(0, reader.feed("sta", 3).size());
    TEST_ASSERT_EQUAL_UINT(0, reader.feed("ts", 2).size());
    auto lines = reader.feed("\n", 1);
    TEST_ASSERT_EQUAL_UINT(1, lines.size());
    TEST_ASSERT_EQUAL_STRING("stats", lines[0].c_str());
}

static void test_overlong_line_is_dropped_and_the_next_one_read() {
    LineReader reader;
    std::string x(300, 'x');
    TEST_ASSERT_EQUAL_UINT(0, reader.feed(x.data(), 200).size());
    TEST_ASSERT_EQUAL_UINT(0, reader.feed(x.data() + 200, 100).size());  // over 256, no newline
    auto lines = reader.feed("end of it\nhello\n", 16);  // the end of the long line: no answer
    TEST_ASSERT_EQUAL_UINT(1, lines.size());
    TEST_ASSERT_EQUAL_STRING("hello", lines[0].c_str());
}

static void test_complete_overlong_line_is_dropped() {
    LineReader reader;
    std::string data = std::string(300, 'y') + "\nstats\n";
    auto lines = reader.feed(data.data(), data.size());
    TEST_ASSERT_EQUAL_UINT(1, lines.size());
    TEST_ASSERT_EQUAL_STRING("stats", lines[0].c_str());
}

static void test_a_line_of_256_characters_is_kept() {
    LineReader reader;
    std::string data = std::string(256, 'z') + "\n";
    TEST_ASSERT_EQUAL_UINT(1, reader.feed(data.data(), data.size()).size());
}

// Json

static void test_json_writer() {
    Json j;
    j.beginObject()
        .key("a")
        .integer(-5)
        .key("b")
        .beginArray()
        .boolean(true)
        .str("q\"\\")
        .beginArray()
        .endArray()
        .endArray()
        .key("c")
        .beginObject()
        .endObject()
        .endObject();
    TEST_ASSERT_EQUAL_STRING("{\"a\": -5, \"b\": [true, \"q\\\"\\\\\", []], \"c\": {}}",
                             j.text().c_str());
}

// Commands

static void test_hello() {
    Emulator emu;
    TEST_ASSERT_EQUAL_STRING("OK {\"protocol\": 1, \"impl\": \"arduino\"}",
                             emu.execute("hello", 0).c_str());
    Emulator other("micropython");
    TEST_ASSERT_TRUE(contains(other.execute("hello", 0), "\"impl\": \"micropython\""));
}

static void test_malformed_commands_answer_err() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    for (const char* line : {"plug lamp", "press zz", "", "   ", "nonsense", "plug", "plug a b c",
                             "state", "state zz", "state 0102"})
        assertErr(emu, line);
    TEST_ASSERT_EQUAL_STRING("ERR empty command", emu.execute("", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR unknown command nonsense", emu.execute("nonsense", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR unknown command press", emu.execute("press x", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR unknown kind lamp", emu.execute("plug lamp", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR wrong number of arguments", emu.execute("plug", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR an id is 16 hex digits", emu.execute("state 0102", 0).c_str());
    assertErr(emu, "state zzzzzzzzzzzzzzzz");  // 16 characters, not hex
}

static void test_execute_strips_trailing_cr_lf() {
    Emulator emu;
    TEST_ASSERT_TRUE(emu.execute("hello\r\n", 0).compare(0, 3, "OK ") == 0);
}

static void test_plug_default_ids_and_reset_restart_the_order() {
    Emulator emu;
    TEST_ASSERT_EQUAL_STRING(KEYCAP1, plug(emu, "keycap").c_str());
    TEST_ASSERT_EQUAL_STRING(KEYCAP2, plug(emu, "keycap").c_str());
    TEST_ASSERT_EQUAL_STRING("{}", run(emu, "reset").c_str());
    TEST_ASSERT_EQUAL_STRING(KEYCAP1, plug(emu, "keycap").c_str());
    TEST_ASSERT_EQUAL_STRING("ee06000000000001", plug(emu, "ring").c_str());
}

static void test_plug_explicit_id_and_duplicates() {
    Emulator emu;
    TEST_ASSERT_EQUAL_STRING("{\"id\": \"0102030405060708\"}",
                             run(emu, "plug keycap 0102030405060708").c_str());
    TEST_ASSERT_EQUAL_STRING("ERR id already plugged",
                             emu.execute("plug ring 0102030405060708", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR id already plugged",
                             emu.execute("plug keycap 0102030405060708", 0).c_str());
    assertErr(emu, "plug keycap 0102");
    // Upper case digits are accepted and the id is answered in lower case.
    TEST_ASSERT_EQUAL_STRING("{\"id\": \"abcdef0123456789\"}",
                             run(emu, "plug slider ABCDEF0123456789").c_str());
}

static void test_a_refused_plug_does_not_use_up_an_order_number() {
    Emulator emu;
    assertErr(emu, "plug keycap 0102");
    TEST_ASSERT_EQUAL_STRING(KEYCAP1, plug(emu, "keycap").c_str());
}

static void test_unknown_module_is_an_error() {
    Emulator emu;
    TEST_ASSERT_EQUAL_STRING("ERR unknown module 0000000000000000",
                             emu.execute("state 0000000000000000", 0).c_str());
    assertErr(emu, "unplug 0000000000000000");
    assertErr(emu, "replug 0000000000000000");
}

static void test_unplug_and_replug() {
    Emulator emu;
    std::string ident = plug(emu, "keycap", 100);
    Slot& slot = emu.slots.at(idOf(ident));
    TEST_ASSERT_TRUE(slot.announcing);
    TEST_ASSERT_EQUAL_UINT32(100, slot.nextAnnounce);
    TEST_ASSERT_EQUAL_STRING("{}", run(emu, "unplug " + ident, 200).c_str());
    TEST_ASSERT_FALSE(slot.announcing);
    TEST_ASSERT_TRUE(slot.model.silent);
    TEST_ASSERT_EQUAL_STRING("{}", run(emu, "replug " + ident, 700).c_str());
    TEST_ASSERT_TRUE(slot.announcing);
    TEST_ASSERT_FALSE(slot.model.silent);
    TEST_ASSERT_EQUAL_UINT32(700, slot.nextAnnounce);
    assertErr(emu, "unplug");
    assertErr(emu, "replug " + ident + " x");
}

static void test_state_of_a_fresh_module() {
    Emulator emu;
    std::string ident = plug(emu, "ring");
    std::string state = run(emu, "state " + ident);
    TEST_ASSERT_TRUE(contains(state, "\"kind\": \"ring\""));
    TEST_ASSERT_TRUE(contains(state, "\"plugged\": true"));
    TEST_ASSERT_TRUE(contains(state, "\"restarts\": 0"));
    TEST_ASSERT_TRUE(contains(state, "\"1:001\": \"0000\""));
    TEST_ASSERT_TRUE(contains(state, "\"1:002\": \"" + std::string(48, '0') + "\""));
    TEST_ASSERT_TRUE(contains(state, "\"1:007\": \"c800\""));
    TEST_ASSERT_TRUE(contains(state, "\"writes\": []"));
    TEST_ASSERT_TRUE(contains(state, "\"commands\": []"));
    TEST_ASSERT_TRUE(contains(state, "\"dropped\": 0"));
    TEST_ASSERT_TRUE(contains(state, "\"gets\": 0"));
}

static void test_state_after_unplug_and_replug() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.slots.at(idOf(ident)).announced = 1;
    run(emu, "unplug " + ident);
    std::string state = run(emu, "state " + ident);
    TEST_ASSERT_TRUE(contains(state, "\"plugged\": false"));
    TEST_ASSERT_TRUE(contains(state, "\"restarts\": 1"));
    run(emu, "replug " + ident);
    TEST_ASSERT_TRUE(contains(run(emu, "state " + ident), "\"plugged\": true"));
}

static void test_state_lists_logs_then_clears_them() {
    Emulator emu;
    std::string ident = plug(emu, "ring");
    Slot& slot = emu.slots.at(idOf(ident));
    slot.model.writes.push_back({1, 1, Bytes{0x10, 0x00}});
    slot.model.commands.push_back({0, 0x81, Bytes()});
    slot.gets = 2;
    std::string state = run(emu, "state " + ident);
    TEST_ASSERT_TRUE(contains(state, "\"writes\": [[1, 1, \"1000\"]]"));
    TEST_ASSERT_TRUE(contains(state, "\"commands\": [[0, 129, \"\"]]"));
    TEST_ASSERT_TRUE(contains(state, "\"gets\": 2"));
    state = run(emu, "state " + ident);
    TEST_ASSERT_TRUE(contains(state, "\"writes\": []"));
    TEST_ASSERT_TRUE(contains(state, "\"commands\": []"));
    TEST_ASSERT_TRUE(contains(state, "\"gets\": 2"));  // a counter: a read does not clear it
}

static void test_state_caps_the_logs_at_32() {
    Emulator emu;
    std::string ident = plug(emu, "ring");
    Slot& slot = emu.slots.at(idOf(ident));
    for (int n = 0; n < 40; n++)
        slot.model.writes.push_back({1, 1, Bytes{static_cast<uint8_t>(n), 0}});
    for (int n = 0; n < 35; n++)
        slot.model.commands.push_back({0, 0x81, Bytes{static_cast<uint8_t>(n)}});
    std::string state = run(emu, "state " + ident);
    TEST_ASSERT_TRUE(contains(state, "[1, 1, \"0800\"], "));  // the oldest kept: 8
    TEST_ASSERT_FALSE(contains(state, "[1, 1, \"0700\"]"));
    TEST_ASSERT_TRUE(contains(state, "[1, 1, \"2700\"]]"));
    TEST_ASSERT_TRUE(contains(state, "[0, 129, \"03\"], "));
    TEST_ASSERT_FALSE(contains(state, "[0, 129, \"02\"]"));
    TEST_ASSERT_TRUE(contains(state, "\"dropped\": 11"));  // 8 writes + 3 commands
    TEST_ASSERT_TRUE(contains(run(emu, "state " + ident), "\"dropped\": 0"));
}

static void test_stats_counts_and_resets() {
    Emulator emu;
    TEST_ASSERT_EQUAL_STRING(
        "{\"frames\": 0, \"gets\": 0, \"sets\": 0, \"commands\": 0, \"bad_crc\": 0}",
        run(emu, "stats").c_str());
    emu.badCrc();
    emu.badCrc(2);
    TEST_ASSERT_TRUE(contains(run(emu, "stats"), "\"bad_crc\": 3"));
    TEST_ASSERT_TRUE(contains(run(emu, "stats"), "\"bad_crc\": 0"));
}

static void test_the_other_commands_are_unknown_for_now() {
    Emulator emu;
    for (const char* word :
         {"press", "release", "click", "turn", "level", "magnet", "mute", "restart", "after"}) {
        std::string answer = emu.execute(std::string(word) + " x", 0);
        TEST_ASSERT_EQUAL_STRING((std::string("ERR unknown command ") + word).c_str(),
                                 answer.c_str());
    }
}

static void test_every_kind_plugs() {
    Emulator emu;
    for (const char* kind : {"keycap", "rotary", "slider", "light", "magnet", "ring"})
        TEST_ASSERT_EQUAL_UINT(16, plug(emu, kind).size());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_reader_assembles_pieces_and_strips_cr);
    RUN_TEST(test_reader_strips_cr);
    RUN_TEST(test_reader_drops_ctrl_c);
    RUN_TEST(test_reader_keeps_a_partial_line);
    RUN_TEST(test_overlong_line_is_dropped_and_the_next_one_read);
    RUN_TEST(test_complete_overlong_line_is_dropped);
    RUN_TEST(test_a_line_of_256_characters_is_kept);
    RUN_TEST(test_json_writer);
    RUN_TEST(test_hello);
    RUN_TEST(test_malformed_commands_answer_err);
    RUN_TEST(test_execute_strips_trailing_cr_lf);
    RUN_TEST(test_plug_default_ids_and_reset_restart_the_order);
    RUN_TEST(test_plug_explicit_id_and_duplicates);
    RUN_TEST(test_a_refused_plug_does_not_use_up_an_order_number);
    RUN_TEST(test_unknown_module_is_an_error);
    RUN_TEST(test_unplug_and_replug);
    RUN_TEST(test_state_of_a_fresh_module);
    RUN_TEST(test_state_after_unplug_and_replug);
    RUN_TEST(test_state_lists_logs_then_clears_them);
    RUN_TEST(test_state_caps_the_logs_at_32);
    RUN_TEST(test_stats_counts_and_resets);
    RUN_TEST(test_the_other_commands_are_unknown_for_now);
    RUN_TEST(test_every_kind_plugs);
    return UNITY_END();
}
