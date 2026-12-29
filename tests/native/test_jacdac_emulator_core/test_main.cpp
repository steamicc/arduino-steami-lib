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

// Output

static void test_output_hands_out_a_line_by_pieces() {
    Output output;
    TEST_ASSERT_EQUAL_STRING("", output.piece().c_str());
    const std::string line = "OK " + std::string(100, 'x');
    output.put(line);
    std::string sent;
    size_t turns = 0;
    while (output.waiting()) {
        const std::string piece = output.piece();
        TEST_ASSERT_LESS_OR_EQUAL_UINT(OUTPUT_PIECE, piece.size());
        sent += piece;
        turns++;
    }
    TEST_ASSERT_EQUAL_STRING((line + "\r\n").c_str(), sent.c_str());
    TEST_ASSERT_EQUAL_UINT(4, turns);
    TEST_ASSERT_EQUAL_STRING("", output.piece().c_str());
}

static void test_output_keeps_the_order_of_the_lines() {
    Output output;
    output.put("OK " + std::string(40, 'a'));
    std::string sent = output.piece();
    output.put("ERR b");  // comes in while the first line is leaving
    while (output.waiting())
        sent += output.piece();
    TEST_ASSERT_EQUAL_STRING(("OK " + std::string(40, 'a') + "\r\nERR b\r\n").c_str(),
                             sent.c_str());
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
    TEST_ASSERT_EQUAL_STRING("OK {\"protocol\": 6, \"impl\": \"arduino\"}",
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
    TEST_ASSERT_EQUAL_STRING("ERR an id is 16 hex digits", emu.execute("press x", 0).c_str());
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
    TEST_ASSERT_TRUE(contains(state, "\"1:001\": \"64\""));
    TEST_ASSERT_TRUE(contains(state, "\"1:002\": \"" + std::string(48, '0') + "\""));
    TEST_ASSERT_TRUE(contains(state, "\"1:007\": \"4b00\""));
    TEST_ASSERT_TRUE(contains(state, "\"1:107\": \"02\""));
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

// Packets, timing and the input commands

using Packets = std::vector<DuePacket>;

static void recv(Emulator& emu, uint8_t flags, const std::string& ident, uint8_t index,
                 uint16_t command, const Bytes& payload, uint16_t crc, uint32_t now) {
    std::array<uint8_t, 8> id = idOf(ident);
    JacdacPacket packet{flags,   id.data(),      index,
                        command, payload.data(), static_cast<uint8_t>(payload.size())};
    emu.receive(flags, id.data(), std::vector<JacdacPacket>{packet}, crc, now);
}

static void get(Emulator& emu, const std::string& ident, uint8_t index, uint16_t reg,
                uint32_t now) {
    recv(emu, 0x01, ident, index, 0x1000 | reg, Bytes(), 0, now);
}

static Packets other(const Packets& packets) {
    Packets out;
    for (const DuePacket& p : packets) {
        if (!(p.index == 0 && p.command == 0))
            out.push_back(p);
    }
    return out;
}

static std::string reg(Emulator& emu, const std::string& ident, const char* key) {
    std::string state = run(emu, "state " + ident);
    size_t at = state.find(std::string("\"") + key + "\": \"");
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, key);
    at += strlen(key) + 5;
    return state.substr(at, state.find('"', at) - at);
}

// Times (relative to `from`) of the non-announce packets with the given low command byte.
static std::vector<uint32_t> times(Emulator& emu, uint32_t from, uint32_t to, uint8_t code) {
    std::vector<uint32_t> out;
    for (uint32_t t = from; t < to; t++) {
        for (const DuePacket& p : other(emu.due(t))) {
            if ((p.command & 0xFF) == code)
                out.push_back(t - from);
        }
    }
    return out;
}

static void assertTimes(const std::vector<uint32_t>& got, std::vector<uint32_t> want) {
    TEST_ASSERT_EQUAL_UINT(want.size(), got.size());
    for (size_t i = 0; i < want.size(); i++)
        TEST_ASSERT_EQUAL_UINT32(want[i], got[i]);
}

static void test_announces_at_plug_time_and_every_523_ms() {
    Emulator emu;
    std::string ident = plug(emu, "keycap", 100);
    std::vector<uint32_t> at;
    std::vector<uint8_t> counters;
    for (uint32_t t = 100; t < 1700; t++) {
        for (const DuePacket& p : emu.due(t)) {
            at.push_back(t);
            counters.push_back(p.payload[0] & 0x0F);
            TEST_ASSERT_TRUE(p.id == idOf(ident));
            TEST_ASSERT_EQUAL_UINT8(0, p.index);
            TEST_ASSERT_EQUAL_UINT16(0, p.command);
            TEST_ASSERT_EQUAL_UINT8(0x63, p.payload[4]);  // 0x1473A263 little endian
        }
    }
    assertTimes(at, {100, 623, 1146, 1669});
    TEST_ASSERT_EQUAL_UINT8(1, counters[0]);
    TEST_ASSERT_EQUAL_UINT8(4, counters[3]);
}

static void test_counter_climbs_to_15_and_state_shows_the_last_announced() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    for (uint32_t t = 0; t < 20 * 523; t += 523) {
        Packets packets = emu.due(t);
        TEST_ASSERT_EQUAL_UINT(1, packets.size());
        TEST_ASSERT_EQUAL_UINT8(std::min<uint32_t>(t / 523 + 1, 15), packets[0].payload[0] & 0x0F);
    }
    TEST_ASSERT_TRUE(contains(run(emu, "state " + ident), "\"restarts\": 15"));
}

static void test_each_module_announces_from_its_own_plug_time() {
    Emulator emu;
    plug(emu, "keycap", 0);
    plug(emu, "slider", 200);
    std::vector<uint32_t> at;
    for (uint32_t t = 0; t < 800; t++) {
        for (size_t n = emu.due(t).size(); n > 0; n--)
            at.push_back(t);
    }
    assertTimes(at, {0, 200, 523, 723});
}

static void test_announces_survive_the_clock_wrap() {
    Emulator emu;
    plug(emu, "keycap", 0xFFFFFF00u);
    std::vector<uint32_t> at;
    uint32_t t = 0xFFFFFF00u;
    for (int n = 0; n < 2000; n++, t++) {
        if (!emu.due(t).empty())
            at.push_back(t - 0xFFFFFF00u);
    }
    assertTimes(at, {0, 523, 1046, 1569});
}

static void test_unplug_stops_announcing_and_replug_resumes_at_once() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    run(emu, "unplug " + ident, 100);
    TEST_ASSERT_TRUE(emu.due(600).empty());
    get(emu, ident, 1, 0x101, 650);
    TEST_ASSERT_TRUE(emu.due(650).empty());
    run(emu, "replug " + ident, 700);
    Packets packets = emu.due(700);
    TEST_ASSERT_EQUAL_UINT(1, packets.size());
    TEST_ASSERT_EQUAL_UINT16(0, packets[0].command);
    TEST_ASSERT_EQUAL_UINT8(2, packets[0].payload[0] & 0x0F);
}

static void test_get_is_answered_after_receive() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    get(emu, ident, 1, 0x101, 10);
    Packets packets = emu.due(10);
    TEST_ASSERT_EQUAL_UINT(1, packets.size());
    TEST_ASSERT_TRUE(packets[0].id == idOf(ident));
    TEST_ASSERT_EQUAL_UINT8(1, packets[0].index);
    TEST_ASSERT_EQUAL_UINT16(0x1101, packets[0].command);
    TEST_ASSERT_TRUE((packets[0].payload == Bytes{0, 0}));
    TEST_ASSERT_TRUE(emu.due(11).empty());
}

static void test_set_is_acked_and_listed_by_state() {
    Emulator emu;
    std::string ident = plug(emu, "ring");
    recv(emu, 0x03, ident, 1, 0x2001, Bytes{0x10, 0x00}, 0xBEEF, 5);
    Packets packets = other(emu.due(5));
    TEST_ASSERT_EQUAL_UINT(1, packets.size());
    TEST_ASSERT_EQUAL_UINT8(0x3F, packets[0].index);
    TEST_ASSERT_EQUAL_UINT16(0xBEEF, packets[0].command);
    TEST_ASSERT_TRUE(packets[0].payload.empty());
    std::string state = run(emu, "state " + ident);
    TEST_ASSERT_TRUE(contains(state, "\"writes\": [[1, 1, \"1000\"]]"));
    TEST_ASSERT_TRUE(contains(state, "\"1:001\": \"1000\""));
    TEST_ASSERT_TRUE(contains(run(emu, "state " + ident), "\"writes\": []"));
}

static void test_receive_counts_only_frames_with_flag_1() {
    Emulator emu;
    std::string ident = plug(emu, "ring");
    recv(emu, 0x00, ident, 0, 0x0000, Bytes{1, 0, 0, 0}, 0, 0);  // an echo: not counted
    std::array<uint8_t, 8> id = idOf(ident);
    Bytes none;
    std::vector<JacdacPacket> two = {{0x01, id.data(), 1, 0x1001, none.data(), 0},
                                     {0x01, id.data(), 1, 0x1002, none.data(), 0}};
    emu.receive(0x01, id.data(), two, 0, 0);
    recv(emu, 0x03, ident, 1, 0x2001, Bytes{0, 0}, 3, 0);
    recv(emu, 0x01, ident, 0, 0x0081, Bytes(), 0, 0);
    emu.badCrc();
    emu.badCrc(2);
    TEST_ASSERT_EQUAL_STRING(
        "{\"frames\": 3, \"gets\": 2, \"sets\": 1, \"commands\": 1, \"bad_crc\": 3}",
        run(emu, "stats").c_str());
    TEST_ASSERT_TRUE(contains(run(emu, "stats"), "\"frames\": 0"));
}

static void test_state_counts_gets_and_caps_the_logs() {
    Emulator emu;
    std::string ident = plug(emu, "ring");
    std::array<uint8_t, 8> id = idOf(ident);
    Bytes none;
    std::vector<JacdacPacket> two = {{0x01, id.data(), 1, 0x1001, none.data(), 0},
                                     {0x01, id.data(), 1, 0x1001, none.data(), 0}};
    emu.receive(0x01, id.data(), two, 0, 0);
    recv(emu, 0x01, ident, 0, 0x0081, Bytes(), 0, 0);
    for (int n = 0; n < 40; n++)
        recv(emu, 0x01, ident, 1, 0x2001, Bytes{static_cast<uint8_t>(n), 0}, 0, 0);
    std::string state = run(emu, "state " + ident);
    TEST_ASSERT_TRUE(contains(state, "\"gets\": 2"));
    TEST_ASSERT_TRUE(contains(state, "\"commands\": [[0, 129, \"\"]]"));
    TEST_ASSERT_TRUE(contains(state, "\"dropped\": 8"));
    TEST_ASSERT_TRUE(contains(state, "[[1, 1, \"0800\"], "));
}

static Bytes ms(uint32_t v) {
    return {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v >> 16),
            static_cast<uint8_t>(v >> 24)};
}

static void test_press_and_release_set_pressure_and_send_event_copies() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    run(emu, "press " + ident, 1000);
    std::vector<uint32_t> at;
    for (uint32_t t = 1000; t < 1200; t += 5) {
        for (const DuePacket& p : other(emu.due(t))) {
            at.push_back(t);
            TEST_ASSERT_EQUAL_UINT8(1, p.index);
            TEST_ASSERT_EQUAL_UINT16(0x8101, p.command);
            TEST_ASSERT_TRUE(p.payload.empty());
        }
    }
    assertTimes(at, {1000, 1020, 1120});
    TEST_ASSERT_EQUAL_STRING("ffff", reg(emu, ident, "1:101").c_str());
    run(emu, "release " + ident, 2000);
    size_t n = 0;
    for (uint32_t t = 2000; t < 2200; t += 5) {
        for (const DuePacket& p : other(emu.due(t))) {
            n++;
            TEST_ASSERT_EQUAL_UINT16(0x8202, p.command);
            TEST_ASSERT_TRUE(ms(1000) == p.payload);  // how long it was down
        }
    }
    TEST_ASSERT_EQUAL_UINT(3, n);
    TEST_ASSERT_EQUAL_STRING("0000", reg(emu, ident, "1:101").c_str());
}

// The event copies sent from `from` up to `to` (excluded).
static Packets events(Emulator& emu, uint32_t from, uint32_t to) {
    Packets out;
    for (uint32_t t = from; t != to; t++) {
        for (const DuePacket& p : other(emu.due(t)))
            out.push_back(p);
    }
    return out;
}

static void test_held_button_sends_a_hold_every_500_ms() {
    const char* kinds[] = {"keycap", "rotary"};
    for (int k = 0; k < 2; k++) {
        Emulator emu;
        std::string ident = plug(emu, kinds[k]);
        emu.due(0);
        run(emu, "press " + ident, 1000);
        Packets got = events(emu, 1000, 2200);
        run(emu, "release " + ident, 2200);
        for (const DuePacket& p : events(emu, 2200, 4000))
            got.push_back(p);
        // Each event has its own counter, shared by its copies; no hold after the release.
        const uint16_t commands[] = {0x8101, 0x8281, 0x8381, 0x8402};
        // Each copy of a hold gives the time at which it leaves, as the kit's Rotary Button.
        const Bytes payloads[] = {{},       {},       {},       ms(500),  ms(520),  ms(620),
                                  ms(1000), ms(1020), ms(1120), ms(1200), ms(1200), ms(1200)};
        TEST_ASSERT_EQUAL_UINT(12, got.size());
        for (size_t i = 0; i < got.size(); i++) {
            TEST_ASSERT_EQUAL_UINT8(k + 1, got[i].index);
            TEST_ASSERT_EQUAL_HEX16(commands[i / 3], got[i].command);
            TEST_ASSERT_TRUE(payloads[i] == got[i].payload);
        }
    }
}

static void test_click_is_too_short_for_a_hold_and_gives_its_duration() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    run(emu, "click " + ident, 1000);
    Packets got = events(emu, 1000, 3000);
    TEST_ASSERT_EQUAL_UINT(5, got.size());  // the up replaced the third copy of the down
    TEST_ASSERT_EQUAL_HEX16(0x8202, got[2].command);
    TEST_ASSERT_TRUE(ms(50) == got[2].payload);
}

static void subscribe(Emulator& emu, const std::string& ident, uint8_t index, uint8_t samples,
                      uint32_t now) {
    recv(emu, 0x03, ident, index, 0x2003, Bytes{samples}, 0xBEEF, now);
}

// The readings the modules send by themselves from `from` up to `to` (excluded), with times.
struct Reading {
    uint32_t at;
    uint8_t index;
    Bytes payload;
};

static std::vector<Reading> readings(Emulator& emu, uint32_t from, uint32_t to) {
    std::vector<Reading> out;
    for (uint32_t t = from; t != to; t++) {
        for (const DuePacket& p : emu.due(t)) {
            if (p.command == 0x1101)
                out.push_back({t, p.index, p.payload});
        }
    }
    return out;
}

static void test_streaming_sends_the_asked_samples_every_102_ms_then_stops() {
    Emulator emu;
    std::string ident = plug(emu, "slider");
    run(emu, "level " + ident + " 50");
    emu.due(0);
    subscribe(emu, ident, 1, 3, 1000);
    std::vector<Reading> got = readings(emu, 1000, 1200);
    TEST_ASSERT_EQUAL_UINT(1, got.size());
    TEST_ASSERT_EQUAL_UINT32(1102, got[0].at);
    TEST_ASSERT_TRUE((Bytes{0x00, 0x80}) == got[0].payload);
    TEST_ASSERT_EQUAL_STRING("02", reg(emu, ident, "1:003").c_str());  // the samples left
    run(emu, "level " + ident + " 100");                               // the current value is sent
    got = readings(emu, 1200, 3000);
    TEST_ASSERT_EQUAL_UINT(2, got.size());
    TEST_ASSERT_EQUAL_UINT32(1204, got[0].at);
    TEST_ASSERT_EQUAL_UINT32(1306, got[1].at);
    TEST_ASSERT_TRUE((Bytes{0x00, 0xFF}) == got[1].payload);
    TEST_ASSERT_EQUAL_STRING("00", reg(emu, ident, "1:003").c_str());
}

static void test_streaming_runs_per_service_and_zero_stops_it() {
    Emulator emu;
    std::string ident = plug(emu, "rotary");
    emu.due(0);
    subscribe(emu, ident, 1, 255, 1000);
    subscribe(emu, ident, 2, 255, 1050);
    std::vector<Reading> got = readings(emu, 1000, 1250);
    const uint32_t at[] = {1102, 1152, 1204};
    const uint8_t index[] = {1, 2, 1};
    TEST_ASSERT_EQUAL_UINT(3, got.size());
    for (size_t i = 0; i < 3; i++) {
        TEST_ASSERT_EQUAL_UINT32(at[i], got[i].at);
        TEST_ASSERT_EQUAL_UINT8(index[i], got[i].index);
        TEST_ASSERT_EQUAL_UINT(index[i] == 1 ? 4 : 2, got[i].payload.size());
    }
    subscribe(emu, ident, 1, 0, 1250);
    got = readings(emu, 1250, 1500);
    TEST_ASSERT_EQUAL_UINT(3, got.size());
    for (const Reading& reading : got)
        TEST_ASSERT_EQUAL_UINT8(2, reading.index);
}

static void test_a_restart_or_an_unplugged_module_sends_no_reading() {
    Emulator emu;
    std::string ident = plug(emu, "slider");
    emu.due(0);
    emu.due(523);
    subscribe(emu, ident, 1, 255, 600);
    run(emu, "unplug " + ident, 650);
    TEST_ASSERT_TRUE(readings(emu, 650, 900).empty());
    run(emu, "replug " + ident, 900);
    TEST_ASSERT_FALSE(readings(emu, 900, 1100).empty());
    run(emu, "restart " + ident, 1100);
    TEST_ASSERT_TRUE(readings(emu, 1100, 2000).empty());
    TEST_ASSERT_EQUAL_STRING("00", reg(emu, ident, "1:003").c_str());
    subscribe(emu, ident, 1, 255, 2000);
    run(emu, "reset", 2050);
    for (uint32_t t = 2050; t < 3000; t++)
        TEST_ASSERT_TRUE(emu.due(t).empty());
}

static void test_streaming_survives_the_clock_wrap() {
    Emulator emu;
    uint32_t start = 0xFFFFFFC0;  // 64 ms before the wrap
    std::string ident = plug(emu, "slider", start);
    emu.due(start);
    subscribe(emu, ident, 1, 2, start);
    std::vector<Reading> got = readings(emu, start, start + 500);
    TEST_ASSERT_EQUAL_UINT(2, got.size());
    TEST_ASSERT_EQUAL_UINT32(102, got[0].at - start);
    TEST_ASSERT_EQUAL_UINT32(204, got[1].at - start);
}

static void test_ring_acks_a_streaming_request_and_sends_nothing() {
    Emulator emu;
    std::string ident = plug(emu, "ring");
    emu.due(0);
    subscribe(emu, ident, 1, 255, 10);
    Packets packets = emu.due(10);
    TEST_ASSERT_EQUAL_UINT(1, packets.size());
    TEST_ASSERT_EQUAL_UINT8(0x3F, packets[0].index);
    TEST_ASSERT_TRUE(readings(emu, 11, 500).empty());
    TEST_ASSERT_FALSE(contains(run(emu, "state " + ident), "\"1:003\""));
}

static void test_a_new_event_drops_the_last_copy_of_the_one_before() {
    Emulator emu;
    std::string twin = plug(emu, "rotary");
    const std::array<uint8_t, 8> twinId = emu.slots.begin()->first;
    std::string ident = plug(emu, "rotary");
    emu.due(0);
    run(emu, "press " + twin, 1000);
    run(emu, "press " + ident, 1000);
    std::vector<uint32_t> downs, ups, twins;
    for (uint32_t t = 1000; t < 1400; t++) {
        if (t == 1100)
            run(emu, "release " + ident, t);
        for (const DuePacket& p : other(emu.due(t))) {
            if (p.id == twinId)
                twins.push_back(t);
            else
                ((p.command & 0xFF) == 1 ? downs : ups).push_back(t);
        }
    }
    assertTimes(downs, {1000, 1020});
    assertTimes(ups, {1100, 1120, 1220});
    assertTimes(twins, {1000, 1020, 1120});  // another module: not concerned
}

static void test_two_events_at_once_are_both_sent() {
    Emulator emu;
    std::string ident = plug(emu, "magnet");
    emu.due(0);
    run(emu, "magnet " + ident + " in", 1000);
    run(emu, "magnet " + ident + " out", 1000);
    std::vector<uint32_t> ins, outs;
    for (uint32_t t = 1000; t < 1400; t++) {
        for (const DuePacket& p : other(emu.due(t)))
            ((p.command & 0xFF) == 1 ? ins : outs).push_back(t);
    }
    assertTimes(ins, {1000, 1020});
    assertTimes(outs, {1000, 1020, 1120});
}

static void test_two_held_buttons_keep_their_own_time() {
    Emulator emu;
    std::string first = plug(emu, "keycap"), second = plug(emu, "keycap");
    emu.due(0);
    run(emu, "press " + first, 1000);
    run(emu, "press " + second, 1200);
    assertTimes(times(emu, 1000, 1800, 0x81), {500, 520, 620, 700, 720});
    run(emu, "release " + first, 1800);
    assertTimes(times(emu, 1800, 2400, 0x81), {20, 400, 420, 520});
}

static void test_hold_survives_the_clock_wrap() {
    Emulator emu;
    uint32_t start = 0xFFFFFF00;  // 256 ms before the wrap
    std::string ident = plug(emu, "keycap", start);
    emu.due(start);
    run(emu, "press " + ident, start);
    Packets got = events(emu, start, start + 700);
    TEST_ASSERT_EQUAL_UINT(6, got.size());
    TEST_ASSERT_TRUE(ms(500) == got[3].payload);
    run(emu, "release " + ident, start + 700);
    TEST_ASSERT_TRUE(ms(700) == events(emu, start + 700, start + 701)[0].payload);
}

static void test_release_without_a_press_has_a_zero_duration() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    run(emu, "release " + ident, 1000);
    Packets got = events(emu, 1000, 1001);
    TEST_ASSERT_EQUAL_UINT(1, got.size());
    TEST_ASSERT_TRUE(ms(0) == got[0].payload);
}

static void test_restart_and_reset_end_a_hold() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    emu.due(523);
    run(emu, "press " + ident, 600);
    events(emu, 600, 700);
    run(emu, "restart " + ident, 700);
    TEST_ASSERT_TRUE(events(emu, 700, 2000).empty());
    run(emu, "press " + ident, 2000);
    run(emu, "reset", 2001);
    for (uint32_t t = 2001; t < 3000; t++)
        TEST_ASSERT_TRUE(emu.due(t).empty());
}

static void test_event_counter_wraps_after_127() {
    Emulator emu;
    std::string ident = plug(emu, "magnet");  // no hold events between two gestures
    Packets packets;
    for (uint32_t n = 0; n < 128; n++) {
        run(emu, "magnet " + ident + " in", n * 1000);
        packets = emu.due(n * 1000 + 100);
        TEST_ASSERT_FALSE(packets.empty());
    }
    TEST_ASSERT_EQUAL_UINT16(1, (packets.back().command >> 8) & 0x7F);
}

static void test_click_timing_down_0_20_up_50_70_170() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    run(emu, "click " + ident, 1000);
    std::vector<uint32_t> downs, ups;
    for (uint32_t t = 1000; t < 1300; t++) {
        for (const DuePacket& p : other(emu.due(t)))
            ((p.command & 0xFF) == 1 ? downs : ups).push_back(t - 1000);
    }
    assertTimes(downs, {0, 20});
    assertTimes(ups, {50, 70, 170});
}

static void test_click_n_repeats_every_100_ms() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    run(emu, "click " + ident + " 3", 1000);
    std::vector<uint32_t> downs, ups;
    for (uint32_t t = 1000; t < 1500; t++) {
        for (const DuePacket& p : other(emu.due(t)))
            ((p.command & 0xFF) == 1 ? downs : ups).push_back(t - 1000);
    }
    assertTimes(downs, {0, 20, 100, 120, 200, 220});
    assertTimes(ups, {50, 70, 150, 170, 250, 270, 370});
}

static void test_rotary_button_is_service_2() {
    Emulator emu;
    std::string ident = plug(emu, "rotary");
    emu.due(0);
    run(emu, "press " + ident, 10);
    Packets packets = emu.due(10);
    TEST_ASSERT_EQUAL_UINT(1, packets.size());
    TEST_ASSERT_EQUAL_UINT8(2, packets[0].index);
    TEST_ASSERT_EQUAL_UINT16(0x8101, packets[0].command);
    TEST_ASSERT_EQUAL_STRING("ffff", reg(emu, ident, "2:101").c_str());
    run(emu, "click " + ident, 100);
}

static void test_press_on_other_kinds_is_an_error() {
    Emulator emu;
    std::string ident = plug(emu, "slider");
    TEST_ASSERT_EQUAL_STRING("ERR slider has no button", emu.execute("press " + ident, 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR slider has no button", emu.execute("click " + ident, 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR count must be at least 1",
                             emu.execute("click " + plug(emu, "keycap") + " 0", 0).c_str());
}

static void test_click_count_is_capped_at_100() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    TEST_ASSERT_EQUAL_STRING("ERR count too large",
                             emu.execute("click " + ident + " 101", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR count too large",
                             emu.execute("click " + ident + " 9999999999", 0).c_str());
    TEST_ASSERT_EQUAL_UINT32(0, emu.delayedCount());
    TEST_ASSERT_EQUAL_STRING("OK {}", emu.execute("click " + ident + " 100", 0).c_str());
}

static void test_delayed_list_is_capped_at_256() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    // Two clicks of 100 would need 400 entries: the second adds nothing.
    TEST_ASSERT_EQUAL_STRING("OK {}", emu.execute("click " + ident + " 100", 0).c_str());
    size_t before = emu.delayedCount();
    TEST_ASSERT_EQUAL_STRING("ERR too many delayed actions",
                             emu.execute("click " + ident + " 100", 0).c_str());
    TEST_ASSERT_EQUAL_UINT32(before, emu.delayedCount());
    // `after` fills the list up to 256, then refuses.
    while (emu.delayedCount() < 256)
        TEST_ASSERT_EQUAL_STRING("OK {}", emu.execute("after 1000 stats", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR too many delayed actions",
                             emu.execute("after 1000 stats", 0).c_str());
    TEST_ASSERT_EQUAL_UINT32(256, emu.delayedCount());
}

static void test_after_refuses_a_delay_above_int32_max() {
    Emulator emu;
    TEST_ASSERT_EQUAL_STRING("OK {}", emu.execute("after 2147483647 stats", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR delay too large",
                             emu.execute("after 2147483648 stats", 0).c_str());
    TEST_ASSERT_EQUAL_UINT32(1, emu.delayedCount());
}

static void test_turn_adds_signed_clicks_and_wraps() {
    Emulator emu;
    std::string ident = plug(emu, "rotary");
    TEST_ASSERT_EQUAL_STRING("{\"position\": 5}", run(emu, "turn " + ident + " 5").c_str());
    TEST_ASSERT_EQUAL_STRING("{\"position\": -3}", run(emu, "turn " + ident + " -8").c_str());
    TEST_ASSERT_EQUAL_STRING("fdffffff", reg(emu, ident, "1:101").c_str());
    TEST_ASSERT_EQUAL_UINT16(0, emu.due(0)[0].command);  // only the announce
    TEST_ASSERT_TRUE(emu.due(10).empty());
    TEST_ASSERT_EQUAL_STRING("{\"position\": -2147483648}",
                             run(emu, "turn " + ident + " 2147483651").c_str());
    TEST_ASSERT_EQUAL_STRING("{\"position\": 2147483647}",
                             run(emu, "turn " + ident + " -1").c_str());
    TEST_ASSERT_EQUAL_STRING("{\"position\": -2147483648}",
                             run(emu, "turn " + ident + " 1").c_str());
    TEST_ASSERT_EQUAL_STRING("ERR turn needs a rotary or a dial",
                             emu.execute("turn " + plug(emu, "keycap") + " 1", 0).c_str());
}

static void test_turn_refuses_a_position_that_is_not_4_bytes() {
    Emulator emu;
    std::string ident = plug(emu, "rotary");
    for (size_t len : {size_t(0), size_t(2), size_t(5)}) {
        recv(emu, 0x01, ident, 1, 0x2101, Bytes(len, 1), 0, 0);
        TEST_ASSERT_EQUAL_STRING("ERR position register is not 4 bytes",
                                 emu.execute("turn " + ident + " 5", 0).c_str());
    }
    recv(emu, 0x01, ident, 1, 0x2101, Bytes(4, 0), 0, 0);
    TEST_ASSERT_EQUAL_STRING("OK {\"position\": 5}",
                             emu.execute("turn " + ident + " 5", 0).c_str());
}

static void test_level_conversions() {
    Emulator emu;
    std::string light = plug(emu, "light"), slider = plug(emu, "slider"),
                magnet = plug(emu, "magnet");
    run(emu, "level " + light + " 50");
    TEST_ASSERT_EQUAL_STRING("0080", reg(emu, light, "1:101").c_str());
    run(emu, "level " + light + " 100");
    TEST_ASSERT_EQUAL_STRING("ffff", reg(emu, light, "1:101").c_str());
    run(emu, "level " + slider + " 50");
    TEST_ASSERT_EQUAL_STRING("0080", reg(emu, slider, "1:101").c_str());
    run(emu, "level " + slider + " 100");
    TEST_ASSERT_EQUAL_STRING("00ff", reg(emu, slider, "1:101").c_str());
    run(emu, "level " + magnet + " 50");
    TEST_ASSERT_EQUAL_STRING("0040", reg(emu, magnet, "1:101").c_str());
    run(emu, "level " + magnet + " -100");
    TEST_ASSERT_EQUAL_STRING("0180", reg(emu, magnet, "1:101").c_str());
}

static void test_level_rounds_ties_to_even() {
    Emulator emu;
    std::string light = plug(emu, "light"), slider = plug(emu, "slider");
    run(emu, "level " + light + " 30");  // 19660.5 -> 19660, not 19661
    TEST_ASSERT_EQUAL_STRING("cc4c", reg(emu, light, "1:101").c_str());
    run(emu, "level " + slider + " 50");  // 127.5 -> 128
    TEST_ASSERT_EQUAL_STRING("0080", reg(emu, slider, "1:101").c_str());
}

static void test_level_rejects_bad_values_and_kinds() {
    Emulator emu;
    std::string light = plug(emu, "light"), magnet = plug(emu, "magnet");
    TEST_ASSERT_EQUAL_STRING("ERR percent out of range",
                             emu.execute("level " + light + " 101", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR percent out of range",
                             emu.execute("level " + light + " -1", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR percent out of range",
                             emu.execute("level " + magnet + " -101", 0).c_str());
    assertErr(emu, "level " + light + " abc");
    TEST_ASSERT_EQUAL_STRING("ERR keycap has no level",
                             emu.execute("level " + plug(emu, "keycap") + " 5", 0).c_str());
}

static void test_level_of_the_climate_action_kit() {
    Emulator emu;
    for (const char* kind : {"moisture", "solar"}) {
        std::string ident = plug(emu, kind);
        run(emu, "level " + ident + " 50");
        TEST_ASSERT_EQUAL_STRING("0080", reg(emu, ident, "1:101").c_str());
        run(emu, "level " + ident + " 100");
        TEST_ASSERT_EQUAL_STRING("ffff", reg(emu, ident, "1:101").c_str());
    }
    TEST_ASSERT_EQUAL_STRING("ERR sonar has no level",
                             emu.execute("level " + plug(emu, "sonar") + " 5", 0).c_str());
}

static void test_distance_in_centimetres() {
    Emulator emu;
    std::string sonar = plug(emu, "sonar");
    run(emu, "distance " + sonar + " 50");
    TEST_ASSERT_EQUAL_STRING("00800000", reg(emu, sonar, "1:101").c_str());
    run(emu, "distance " + sonar + " 400");
    TEST_ASSERT_EQUAL_STRING("00000400", reg(emu, sonar, "1:101").c_str());
    run(emu, "distance " + sonar + " 0");
    TEST_ASSERT_EQUAL_STRING("00000000", reg(emu, sonar, "1:101").c_str());
}

static void test_distance_rejects_bad_values_and_kinds() {
    Emulator emu;
    std::string sonar = plug(emu, "sonar"), light = plug(emu, "light");
    for (const char* bad : {"abc", "nan", "inf", "0x10", "5x"})
        assertErr(emu, "distance " + sonar + " " + bad);
    assertErr(emu, "distance " + sonar);
    TEST_ASSERT_EQUAL_STRING("ERR distance out of range",
                             emu.execute("distance " + sonar + " -1", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR distance out of range",
                             emu.execute("distance " + sonar + " 1001", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR light has no distance",
                             emu.execute("distance " + light + " 5", 0).c_str());
}

static void test_ph_sets_the_reading() {
    Emulator emu;
    std::string ph = plug(emu, "ph"), light = plug(emu, "light");
    const struct {
        const char* value;
        const char* raw;
    } expected[] = {{"0", "0000"}, {"6.5", "0068"}, {"7", "0070"}, {"14", "00e0"}};
    for (const auto& e : expected) {
        run(emu, "ph " + ph + " " + e.value);
        TEST_ASSERT_EQUAL_STRING(e.raw, reg(emu, ph, "1:101").c_str());
    }
    for (const char* bad : {"abc", "nan", "-0.1", "14.1"})
        assertErr(emu, "ph " + ph + " " + bad);
    assertErr(emu, "ph " + ph);
    TEST_ASSERT_EQUAL_STRING("00e0", reg(emu, ph, "1:101").c_str());
    TEST_ASSERT_EQUAL_STRING("ERR light has no pH", emu.execute("ph " + light + " 7", 0).c_str());
}

static void test_dial_and_touch_answer_the_gestures() {
    Emulator emu;
    std::string dial = plug(emu, "dial"), touch = plug(emu, "touch");
    TEST_ASSERT_EQUAL_STRING("{\"position\": -7}", run(emu, "turn " + dial + " -7").c_str());
    TEST_ASSERT_EQUAL_STRING("f9ffffff", reg(emu, dial, "2:101").c_str());
    TEST_ASSERT_EQUAL_STRING("0000", reg(emu, dial, "1:101").c_str());  // its button comes first
    for (const std::string& ident : {dial, touch}) {
        run(emu, "press " + ident);
        TEST_ASSERT_EQUAL_STRING("ffff", reg(emu, ident, "1:101").c_str());
        run(emu, "release " + ident);
        TEST_ASSERT_EQUAL_STRING("0000", reg(emu, ident, "1:101").c_str());
    }
    TEST_ASSERT_EQUAL_STRING("ERR lights has no button",
                             emu.execute("press " + plug(emu, "lights"), 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR turn needs a rotary or a dial",
                             emu.execute("turn " + touch + " 1", 0).c_str());
}

static void test_line_sets_each_spot() {
    Emulator emu;
    std::string line = plug(emu, "line");
    run(emu, "line " + line + " 0 50 100");
    TEST_ASSERT_EQUAL_STRING("0000", reg(emu, line, "1:101").c_str());
    TEST_ASSERT_EQUAL_STRING("0080", reg(emu, line, "2:101").c_str());
    TEST_ASSERT_EQUAL_STRING("ffff", reg(emu, line, "3:101").c_str());
}

static void test_line_rejects_bad_values_and_kinds() {
    Emulator emu;
    std::string line = plug(emu, "line");
    run(emu, "line " + line + " 10 20 100");
    for (const char* bad : {" 0 50", " 0 50 100 0", " 0 50 101", " 0 -1 10", " 0 nan 10", " x 0 0"})
        assertErr(emu, "line " + line + bad);
    TEST_ASSERT_EQUAL_STRING("ffff", reg(emu, line, "3:101").c_str());  // nothing was changed
    TEST_ASSERT_EQUAL_STRING("ERR light has no line",
                             emu.execute("line " + plug(emu, "light") + " 0 50 100", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR line has no level",
                             emu.execute("level " + line + " 5", 0).c_str());
}

static void test_bad_numbers_are_errors() {
    Emulator emu;
    std::string light = plug(emu, "light"), rotary = plug(emu, "rotary");
    std::string keycap = plug(emu, "keycap");
    for (const char* bad : {"abc", "1e400", "nan", "inf", "-inf", "3.5", "", "5x", "0x10"}) {
        assertErr(emu, "turn " + rotary + " " + bad);
        if (*bad != '\0')  // "click <id> " is a single click
            assertErr(emu, "click " + keycap + " " + bad);
        assertErr(emu, "after " + std::string(bad) + " hello");
        if (std::string(bad) != "3.5")  // a fine percentage
            assertErr(emu, "level " + light + " " + bad);
    }
    assertErr(emu, "level " + light + " 1e400");
    assertErr(emu, "turn " + rotary + " 99999999999999999999");
    assertErr(emu, "after 99999999999999999999 hello");
    TEST_ASSERT_EQUAL_STRING("OK {}", emu.execute("level " + light + " 1e1", 0).c_str());
}

static void test_magnet_in_out() {
    Emulator emu;
    std::string ident = plug(emu, "magnet");
    emu.due(0);
    run(emu, "magnet " + ident + " in", 100);
    Packets packets = emu.due(100);
    TEST_ASSERT_EQUAL_UINT(1, packets.size());
    TEST_ASSERT_EQUAL_UINT8(1, packets[0].index);
    TEST_ASSERT_EQUAL_UINT16(0x8101, packets[0].command);
    TEST_ASSERT_EQUAL_STRING("0040", reg(emu, ident, "1:101").c_str());
    emu.due(220);  // the other copies
    run(emu, "magnet " + ident + " out", 500);
    packets = other(emu.due(500));
    TEST_ASSERT_EQUAL_UINT16(0x8202, packets[0].command);
    TEST_ASSERT_EQUAL_STRING("0000", reg(emu, ident, "1:101").c_str());
    TEST_ASSERT_EQUAL_STRING("ERR magnet takes in or out",
                             emu.execute("magnet " + ident + " up", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR magnet needs a magnet module",
                             emu.execute("magnet " + plug(emu, "keycap") + " in", 0).c_str());
}

static void test_mute_get_ack_none() {
    Emulator emu;
    std::string ident = plug(emu, "ring");
    emu.due(0);
    run(emu, "mute " + ident + " get");
    get(emu, ident, 1, 1, 1);
    TEST_ASSERT_TRUE(emu.due(1).empty());
    recv(emu, 0x03, ident, 1, 0x2001, Bytes{1, 0}, 7, 2);
    TEST_ASSERT_EQUAL_UINT(1, emu.due(2).size());
    run(emu, "mute " + ident + " ack");
    recv(emu, 0x03, ident, 1, 0x2001, Bytes{2, 0}, 8, 3);
    TEST_ASSERT_TRUE(emu.due(3).empty());
    get(emu, ident, 1, 1, 4);
    TEST_ASSERT_EQUAL_UINT(1, emu.due(4).size());
    run(emu, "mute " + ident + " none");
    recv(emu, 0x03, ident, 1, 0x2001, Bytes{3, 0}, 9, 5);
    TEST_ASSERT_EQUAL_UINT(1, emu.due(5).size());
    TEST_ASSERT_EQUAL_STRING("ERR mute takes get, ack or none",
                             emu.execute("mute " + ident + " loud", 0).c_str());
}

// Two starts with no announce in between are one start for the board.
static void test_restart_refused_until_the_module_announced_since_its_start() {
    Emulator emu;
    std::string ident = plug(emu, "ring");
    run(emu, "plug light");
    TEST_ASSERT_EQUAL_STRING("ERR restart not visible yet",
                             emu.execute("restart " + ident, 0).c_str());
    emu.due(0);
    emu.due(523);
    recv(emu, 0x03, ident, 1, 0x2001, Bytes{9, 0}, 1, 530);
    emu.due(530);
    TEST_ASSERT_EQUAL_STRING("OK {}", emu.execute("restart " + ident, 540).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR restart not visible yet",
                             emu.execute("restart " + ident, 540).c_str());
    Packets packets = emu.due(540);
    TEST_ASSERT_EQUAL_UINT(1, packets.size());
    TEST_ASSERT_EQUAL_UINT16(0, packets[0].command);
    TEST_ASSERT_EQUAL_UINT8(1, packets[0].payload[0] & 0x0F);
    std::string state = run(emu, "state " + ident);
    TEST_ASSERT_TRUE(contains(state, "\"1:001\": \"64\""));
    TEST_ASSERT_TRUE(contains(state, "\"restarts\": 1"));
}

// The counter 1 twice in a row: the second restart comes before the announce of the counter 2.
static void test_a_second_restart_announces_the_same_counter() {
    Emulator emu;
    std::string ident = plug(emu, "ring");
    TEST_ASSERT_EQUAL_UINT8(1, emu.due(0)[0].payload[0] & 0x0F);
    TEST_ASSERT_EQUAL_STRING("OK {}", emu.execute("restart " + ident, 100).c_str());
    TEST_ASSERT_EQUAL_UINT8(1, emu.due(100)[0].payload[0] & 0x0F);
    run(emu, "after 350 restart " + ident, 100);
    TEST_ASSERT_TRUE(emu.due(449).empty());
    Packets packets = emu.due(450);
    TEST_ASSERT_EQUAL_UINT(1, packets.size());
    TEST_ASSERT_EQUAL_UINT8(1, packets[0].payload[0] & 0x0F);
    TEST_ASSERT_EQUAL_UINT8(2, emu.due(973)[0].payload[0] & 0x0F);
}

static void test_restart_with_a_delay_announces_that_much_later() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    emu.due(523);
    TEST_ASSERT_EQUAL_STRING("OK {}", emu.execute("restart " + ident + " 300", 600).c_str());
    for (uint32_t t = 600; t < 900; t++)
        TEST_ASSERT_TRUE(emu.due(t).empty());
    TEST_ASSERT_TRUE(contains(run(emu, "state " + ident, 899), "\"restarts\": 0"));
    Packets packets = emu.due(900);
    TEST_ASSERT_EQUAL_UINT(1, packets.size());
    TEST_ASSERT_EQUAL_UINT16(0, packets[0].command);
    TEST_ASSERT_EQUAL_UINT8(1, packets[0].payload[0] & 0x0F);
    TEST_ASSERT_TRUE(emu.due(1422).empty());
    TEST_ASSERT_EQUAL_UINT8(2, emu.due(1423)[0].payload[0] & 0x0F);
    // Without a delay, or with 0, the announce leaves at once.
    run(emu, "restart " + ident + " 0", 1500);
    TEST_ASSERT_EQUAL_UINT8(1, emu.due(1500)[0].payload[0] & 0x0F);
}

// What a real module does between its start and its first announce.
static void test_events_and_answers_leave_before_a_delayed_announce() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    emu.due(523);
    run(emu, "press " + ident, 550);
    emu.due(550);
    run(emu, "restart " + ident + " 300", 600);
    run(emu, "click " + ident, 650);
    Packets packets = events(emu, 650, 900);
    TEST_ASSERT_EQUAL_UINT(5, packets.size());  // the release replaces the last copy of the press
    TEST_ASSERT_EQUAL_UINT16(0x8101, packets[0].command);  // counted from 1 again
    TEST_ASSERT_EQUAL_UINT16(0x8202, packets[2].command);
    get(emu, ident, 1, 0x101, 700);
    packets = emu.due(700);
    TEST_ASSERT_EQUAL_UINT(1, packets.size());
    TEST_ASSERT_EQUAL_UINT16(0x1101, packets[0].command);
    TEST_ASSERT_EQUAL_UINT16(0, emu.due(900)[0].command);
}

// Plugging a module in makes it announce: a delay still running is dropped.
static void test_unplug_and_replug_during_a_delayed_announce() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    run(emu, "restart " + ident + " 300", 100);
    run(emu, "unplug " + ident, 150);
    run(emu, "press " + ident, 160);
    for (uint32_t t = 150; t < 1000; t++)
        TEST_ASSERT_TRUE(emu.due(t).empty());  // neither the event nor the announce
    TEST_ASSERT_EQUAL_STRING("ERR restart not visible yet",
                             emu.execute("restart " + ident, 1000).c_str());
    run(emu, "replug " + ident, 1000);
    Packets packets = emu.due(1000);
    TEST_ASSERT_EQUAL_UINT(1, packets.size());
    TEST_ASSERT_EQUAL_UINT16(0, packets[0].command);
    TEST_ASSERT_EQUAL_UINT8(1, packets[0].payload[0] & 0x0F);
    run(emu, "restart " + ident + " 300", 1100);
    run(emu, "replug " + ident, 1200);  // not unplugged: the same
    TEST_ASSERT_EQUAL_UINT8(1, emu.due(1200)[0].payload[0] & 0x0F);
    TEST_ASSERT_TRUE(emu.due(1400).empty());
    TEST_ASSERT_EQUAL_UINT8(2, emu.due(1723)[0].payload[0] & 0x0F);
}

static void test_restart_rejects_a_bad_delay() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    TEST_ASSERT_EQUAL_STRING("ERR delay must not be negative",
                             emu.execute("restart " + ident + " -1", 10).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR invalid number soon",
                             emu.execute("restart " + ident + " soon", 10).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR delay too large",
                             emu.execute("restart " + ident + " 2147483648", 10).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR wrong number of arguments",
                             emu.execute("restart " + ident + " 1 2", 10).c_str());
    // The arguments are counted first: a suite finds out that way whether an emulator takes
    // the delay, with the id of no module.
    TEST_ASSERT_EQUAL_STRING("ERR unknown module 0000000000000000",
                             emu.execute("restart 0000000000000000 0", 10).c_str());
    TEST_ASSERT_EQUAL_UINT8(2, emu.due(523)[0].payload[0] & 0x0F);  // nothing restarted
}

static void test_restart_resets_the_event_counter() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    emu.due(523);
    run(emu, "press " + ident, 600);
    emu.due(600);
    run(emu, "restart " + ident, 700);
    run(emu, "press " + ident, 800);
    Packets packets = emu.due(800);
    size_t n = 0;
    for (const DuePacket& p : packets) {
        if (p.index == 1) {
            n++;
            TEST_ASSERT_EQUAL_UINT16(0x8101, p.command);  // counter back at 1
        }
    }
    TEST_ASSERT_EQUAL_UINT(1, n);
}

// A copy sent after the restart announce would count as a new press for the library.
static void test_a_restart_forgets_the_copies_not_sent_yet() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    emu.due(523);
    run(emu, "press " + ident, 600);
    TEST_ASSERT_EQUAL_UINT(2, events(emu, 600, 630).size());
    run(emu, "restart " + ident, 700);
    TEST_ASSERT_TRUE(events(emu, 700, 1000).empty());
}

static void test_restart_of_an_unplugged_module_is_an_error() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    emu.due(523);
    run(emu, "unplug " + ident, 600);
    TEST_ASSERT_EQUAL_STRING("ERR module is unplugged",
                             emu.execute("restart " + ident, 700).c_str());
}

static void test_announce_wakes_up_after_plug_replug_and_restart() {
    Emulator emu;
    TEST_ASSERT_TRUE(emu.due(0).empty());
    std::string ident = plug(emu, "keycap", 10);
    TEST_ASSERT_EQUAL_UINT(1, emu.due(10).size());
    emu.due(533);
    run(emu, "unplug " + ident, 600);
    TEST_ASSERT_TRUE(emu.due(1010).empty());
    run(emu, "replug " + ident, 1100);
    TEST_ASSERT_EQUAL_UINT(1, emu.due(1100).size());
    run(emu, "restart " + ident, 1200);
    TEST_ASSERT_EQUAL_UINT8(1, emu.due(1200)[0].payload[0] & 0x0F);
}

static void test_after_runs_later_and_drops_the_answer() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    TEST_ASSERT_EQUAL_STRING("OK {}", emu.execute("after 300 release " + ident, 1000).c_str());
    run(emu, "press " + ident, 1000);
    Packets packets = other(emu.due(1000));
    TEST_ASSERT_EQUAL_UINT(1, packets.size());
    TEST_ASSERT_EQUAL_UINT16(0x8101, packets[0].command);
    TEST_ASSERT_EQUAL_UINT(2, other(emu.due(1200)).size());
    packets = other(emu.due(1300));
    TEST_ASSERT_EQUAL_UINT(1, packets.size());
    TEST_ASSERT_EQUAL_UINT16(0x8202, packets[0].command);
    TEST_ASSERT_EQUAL_STRING("0000", reg(emu, ident, "1:101").c_str());
}

static void test_after_and_reset_clear_delayed_actions() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    run(emu, "after 100 press " + ident);
    run(emu, "reset");
    TEST_ASSERT_EQUAL_UINT(0, emu.delayedCount());
    TEST_ASSERT_TRUE(emu.due(500).empty());
}

static void test_reset_drops_answers_events_and_announces() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    get(emu, ident, 1, 0x101, 0);   // an answer queued
    run(emu, "press " + ident, 0);  // events queued
    run(emu, "reset");
    TEST_ASSERT_TRUE(emu.due(0).empty());
    TEST_ASSERT_TRUE(emu.due(1000).empty());
}

static void test_delayed_reset_does_not_bring_back_older_actions() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    run(emu, "after 100 reset");
    run(emu, "after 200 plug slider");
    emu.due(100);
    TEST_ASSERT_TRUE(emu.slots.empty());
    TEST_ASSERT_EQUAL_UINT(0, emu.delayedCount());
    TEST_ASSERT_TRUE(emu.due(300).empty());
    assertErr(emu, "state " + ident);
}

static void test_delayed_click_keeps_its_timing() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    run(emu, "after 100 click " + ident + " 2");
    std::vector<uint32_t> downs, ups;
    for (uint32_t t = 0; t < 500; t++) {
        for (const DuePacket& p : other(emu.due(t)))
            ((p.command & 0xFF) == 1 ? downs : ups).push_back(t);
    }
    assertTimes(downs, {100, 120, 200, 220});
    assertTimes(ups, {150, 170, 250, 270, 370});
    TEST_ASSERT_EQUAL_UINT(0, emu.delayedCount());
}

static void test_after_rejects_bad_arguments() {
    Emulator emu;
    assertErr(emu, "after x press 1");
    TEST_ASSERT_EQUAL_STRING("ERR after takes a delay and a command",
                             emu.execute("after 100", 0).c_str());
    TEST_ASSERT_EQUAL_STRING("ERR delay must not be negative",
                             emu.execute("after -1 hello", 0).c_str());
}

static void test_idle_due_returns_the_shared_empty_vector() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    run(emu, "press " + ident, 0);
    emu.due(0);
    emu.due(20);
    emu.due(120);  // the announce and the three event copies are out
    run(emu, "release " + ident, 120);
    emu.due(120);
    emu.due(140);
    emu.due(240);  // and those of the up
    const Packets* first = &emu.due(241);
    TEST_ASSERT_TRUE(first->empty());
    for (uint32_t t = 242; t < 523; t++) {
        const Packets& idle = emu.due(t);
        TEST_ASSERT_TRUE(idle.empty());
        TEST_ASSERT_TRUE(&idle == first);
    }
    TEST_ASSERT_FALSE(emu.due(523).empty());  // the next announce is still due on time
}

static void test_events_of_a_silent_module_are_dropped() {
    Emulator emu;
    std::string ident = plug(emu, "keycap");
    emu.due(0);
    run(emu, "press " + ident, 100);
    run(emu, "unplug " + ident, 100);
    TEST_ASSERT_TRUE(emu.due(100).empty());
    TEST_ASSERT_TRUE(emu.due(200).empty());
}

static void test_every_kind_plugs() {
    Emulator emu;
    for (const char* kind :
         {"keycap",        "rotary", "slider", "light",  "magnet", "ring",      "moisture", "solar",
          "sonar",         "dial",   "touch",  "lights", "line",   "ph",        "servo",    "env",
          "accelerometer", "relay",  "haptic", "strip",  "power",  "ultrasonic"})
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
    RUN_TEST(test_output_hands_out_a_line_by_pieces);
    RUN_TEST(test_output_keeps_the_order_of_the_lines);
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
    RUN_TEST(test_every_kind_plugs);
    RUN_TEST(test_announces_at_plug_time_and_every_523_ms);
    RUN_TEST(test_counter_climbs_to_15_and_state_shows_the_last_announced);
    RUN_TEST(test_each_module_announces_from_its_own_plug_time);
    RUN_TEST(test_announces_survive_the_clock_wrap);
    RUN_TEST(test_unplug_stops_announcing_and_replug_resumes_at_once);
    RUN_TEST(test_get_is_answered_after_receive);
    RUN_TEST(test_set_is_acked_and_listed_by_state);
    RUN_TEST(test_receive_counts_only_frames_with_flag_1);
    RUN_TEST(test_state_counts_gets_and_caps_the_logs);
    RUN_TEST(test_press_and_release_set_pressure_and_send_event_copies);
    RUN_TEST(test_held_button_sends_a_hold_every_500_ms);
    RUN_TEST(test_click_is_too_short_for_a_hold_and_gives_its_duration);
    RUN_TEST(test_streaming_sends_the_asked_samples_every_102_ms_then_stops);
    RUN_TEST(test_streaming_runs_per_service_and_zero_stops_it);
    RUN_TEST(test_a_restart_or_an_unplugged_module_sends_no_reading);
    RUN_TEST(test_streaming_survives_the_clock_wrap);
    RUN_TEST(test_ring_acks_a_streaming_request_and_sends_nothing);
    RUN_TEST(test_two_held_buttons_keep_their_own_time);
    RUN_TEST(test_a_new_event_drops_the_last_copy_of_the_one_before);
    RUN_TEST(test_two_events_at_once_are_both_sent);
    RUN_TEST(test_a_restart_forgets_the_copies_not_sent_yet);
    RUN_TEST(test_hold_survives_the_clock_wrap);
    RUN_TEST(test_release_without_a_press_has_a_zero_duration);
    RUN_TEST(test_restart_and_reset_end_a_hold);
    RUN_TEST(test_event_counter_wraps_after_127);
    RUN_TEST(test_click_timing_down_0_20_up_50_70_170);
    RUN_TEST(test_click_n_repeats_every_100_ms);
    RUN_TEST(test_rotary_button_is_service_2);
    RUN_TEST(test_press_on_other_kinds_is_an_error);
    RUN_TEST(test_click_count_is_capped_at_100);
    RUN_TEST(test_delayed_list_is_capped_at_256);
    RUN_TEST(test_after_refuses_a_delay_above_int32_max);
    RUN_TEST(test_turn_adds_signed_clicks_and_wraps);
    RUN_TEST(test_turn_refuses_a_position_that_is_not_4_bytes);
    RUN_TEST(test_level_conversions);
    RUN_TEST(test_level_rounds_ties_to_even);
    RUN_TEST(test_level_rejects_bad_values_and_kinds);
    RUN_TEST(test_level_of_the_climate_action_kit);
    RUN_TEST(test_distance_in_centimetres);
    RUN_TEST(test_distance_rejects_bad_values_and_kinds);
    RUN_TEST(test_ph_sets_the_reading);
    RUN_TEST(test_dial_and_touch_answer_the_gestures);
    RUN_TEST(test_line_sets_each_spot);
    RUN_TEST(test_line_rejects_bad_values_and_kinds);
    RUN_TEST(test_bad_numbers_are_errors);
    RUN_TEST(test_magnet_in_out);
    RUN_TEST(test_mute_get_ack_none);
    RUN_TEST(test_restart_refused_until_the_module_announced_since_its_start);
    RUN_TEST(test_a_second_restart_announces_the_same_counter);
    RUN_TEST(test_restart_with_a_delay_announces_that_much_later);
    RUN_TEST(test_events_and_answers_leave_before_a_delayed_announce);
    RUN_TEST(test_unplug_and_replug_during_a_delayed_announce);
    RUN_TEST(test_restart_rejects_a_bad_delay);
    RUN_TEST(test_restart_resets_the_event_counter);
    RUN_TEST(test_restart_of_an_unplugged_module_is_an_error);
    RUN_TEST(test_announce_wakes_up_after_plug_replug_and_restart);
    RUN_TEST(test_after_runs_later_and_drops_the_answer);
    RUN_TEST(test_after_and_reset_clear_delayed_actions);
    RUN_TEST(test_reset_drops_answers_events_and_announces);
    RUN_TEST(test_delayed_reset_does_not_bring_back_older_actions);
    RUN_TEST(test_delayed_click_keeps_its_timing);
    RUN_TEST(test_after_rejects_bad_arguments);
    RUN_TEST(test_idle_due_returns_the_shared_empty_vector);
    RUN_TEST(test_events_of_a_silent_module_are_dropped);
    return UNITY_END();
}
