// SPDX-License-Identifier: GPL-3.0-or-later

// The frame codec of the kit's radio messages (SteamiRadioMsg.h), the twin of steami.radio_msg of
// micropython-steami-lib: the cases of tests/test_steami_radio_msg_mock.py and the vectors of
// tests/vectors/radio_msg.json, which both codecs reproduce byte for byte. No bluetooth here.
//
// The suite counts the calls of operator new: the codec of the last test must make none.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unity.h>

#include <cstdlib>
#include <new>
#include <string>
#include <vector>

#include "SteamiRadioMsg.h"
#include "radio_msg_vectors.h"

namespace {

int allocations = 0;

}  // namespace

void* operator new(std::size_t size) {
    allocations++;
    void* p = malloc(size);
    if (p == nullptr) {
        throw std::bad_alloc();
    }
    return p;
}
void* operator new[](std::size_t size) {
    allocations++;
    void* p = malloc(size);
    if (p == nullptr) {
        throw std::bad_alloc();
    }
    return p;
}
void operator delete(void* p) noexcept {
    free(p);
}
void operator delete[](void* p) noexcept {
    free(p);
}
void operator delete(void* p, std::size_t) noexcept {
    free(p);
}
void operator delete[](void* p, std::size_t) noexcept {
    free(p);
}

namespace {

using namespace steami_radio_msg;
using Bytes = std::vector<uint8_t>;

Bytes fromHex(const char* hex) {
    Bytes out;
    for (size_t i = 0; hex[i] != '\0' && hex[i + 1] != '\0'; i += 2) {
        char pair[3] = {hex[i], hex[i + 1], '\0'};
        out.push_back(static_cast<uint8_t>(strtoul(pair, nullptr, 16)));
    }
    return out;
}

Bytes bytesOf(const char* s) {
    return Bytes(reinterpret_cast<const uint8_t*>(s),
                 reinterpret_cast<const uint8_t*>(s) + strlen(s));
}

Bytes bytesWithNul(const char* name, const char* value) {
    Bytes out = bytesOf(name);
    out.push_back(0);
    const Bytes v = bytesOf(value);
    out.insert(out.end(), v.begin(), v.end());
    return out;
}

struct Frames {
    uint8_t data[MAX_FRAMES][FRAME_MAX];
    uint8_t lens[MAX_FRAMES];
    uint8_t count;

    Bytes frame(size_t i) const { return Bytes(data[i], data[i] + lens[i]); }
};

Frames encodeBody(uint8_t group, uint16_t sender, uint8_t msgid, uint8_t kind, const Bytes& body) {
    Frames f;
    memset(&f, 0, sizeof(f));
    f.count = encode(group, sender, msgid, kind, body.data(), body.size(), f.data, f.lens);
    return f;
}

bool feedFrame(Reassembler& r, const Bytes& frame, uint32_t now, Message& out) {
    return r.feed(frame.data(), frame.size(), now, out);
}

void assertBytes(const Bytes& expected, const uint8_t* actual, size_t len) {
    TEST_ASSERT_EQUAL_UINT32(expected.size(), len);
    if (!expected.empty()) {
        TEST_ASSERT_EQUAL_UINT8_ARRAY(expected.data(), actual, expected.size());
    }
}

// Unity here has no double support: compare the doubles themselves (NaN never equal).
void assertSame(double expected, double actual) {
    TEST_ASSERT_TRUE_MESSAGE(expected == actual, "double differs");
}

void assertMessage(const Message& m, uint8_t group, uint16_t sender, uint8_t msgid, uint8_t kind,
                   const Bytes& body) {
    TEST_ASSERT_EQUAL_UINT8(group, m.group);
    TEST_ASSERT_EQUAL_UINT16(sender, m.sender);
    TEST_ASSERT_EQUAL_UINT8(msgid, m.msgid);
    TEST_ASSERT_EQUAL_UINT8(kind, m.kind);
    assertBytes(body, m.body, m.len);
}

// ---- encode ----------------------------------------------------------------------------------

void test_encode_short() {
    const Frames f = encodeBody(5, 0x4CAE, 7, 0, bytesOf("hi"));
    TEST_ASSERT_EQUAL_UINT8(1, f.count);
    TEST_ASSERT_TRUE(fromHex("0305ae4c0701006869") == f.frame(0));
}

void test_encode_splits_22() {
    Bytes body;
    for (int i = 0; i < 60; i++) {
        body.push_back(static_cast<uint8_t>(i));
    }
    const Frames f = encodeBody(1, 2, 3, 0, body);
    TEST_ASSERT_EQUAL_UINT8(3, f.count);
    Bytes joined;
    const uint8_t expectedTotals[3] = {0x03, 0x13, 0x23};
    for (size_t i = 0; i < 3; i++) {
        TEST_ASSERT_EQUAL_UINT8(expectedTotals[i], f.data[i][5]);
        TEST_ASSERT_TRUE(f.lens[i] <= FRAME_MAX);
        joined.insert(joined.end(), f.data[i] + 7, f.data[i] + f.lens[i]);
    }
    TEST_ASSERT_TRUE(body == joined);
}

void test_empty_body_is_one_frame() {
    const Frames f = encodeBody(1, 2, 3, 0, Bytes());
    TEST_ASSERT_EQUAL_UINT8(1, f.count);
    TEST_ASSERT_TRUE(Bytes({3, 1, 2, 0, 3, 0x01, 0}) == f.frame(0));
}

void test_too_long() {
    TEST_ASSERT_EQUAL_UINT8(6, encodeBody(1, 2, 3, 0, Bytes(128, 'x')).count);
    TEST_ASSERT_EQUAL_UINT8(0, encodeBody(1, 2, 3, 0, Bytes(129, 'x')).count);
}

void test_encode_rejects_bad_kind_and_null_body() {
    TEST_ASSERT_EQUAL_UINT8(0, encodeBody(1, 1, 1, 4, bytesOf("x")).count);
    TEST_ASSERT_EQUAL_UINT8(0, encodeBody(1, 1, 1, 255, bytesOf("x")).count);
    Frames f;
    TEST_ASSERT_EQUAL_UINT8(0, encode(1, 1, 1, 0, nullptr, 3, f.data, f.lens));
    TEST_ASSERT_EQUAL_UINT8(1, encode(1, 1, 1, 0, nullptr, 0, f.data, f.lens));
}

void test_encode_accepts_range_limits() {
    TEST_ASSERT_TRUE(fromHex("03ffffffff0100") == encodeBody(255, 65535, 255, 0, Bytes()).frame(0));
    const Frames f = encodeBody(255, 65535, 255, 3, Bytes());
    TEST_ASSERT_EQUAL_UINT8(3, f.data[0][6]);
    TEST_ASSERT_TRUE(fromHex("03000000000100") == encodeBody(0, 0, 0, 0, Bytes()).frame(0));
}

// ---- Reassembler -----------------------------------------------------------------------------

void test_roundtrip_utf8_split() {
    Bytes body = bytesOf("aaaaaaaaaaaaaaaaaaaaa");  // 21 bytes, then the two of "é", then "b"
    body.push_back(0xC3);
    body.push_back(0xA9);
    body.push_back('b');
    const Frames f = encodeBody(9, 0x1234, 200, 0, body);
    TEST_ASSERT_EQUAL_UINT8(2, f.count);
    TEST_ASSERT_EQUAL_UINT8(0xC3, f.frame(0).back());  // the first byte of é ends the first frame
    Reassembler r;
    Message m;
    TEST_ASSERT_FALSE(feedFrame(r, f.frame(1), 0, m));
    TEST_ASSERT_TRUE(feedFrame(r, f.frame(0), 1, m));
    assertMessage(m, 9, 0x1234, 200, 0, body);
    ParsedBody p;
    TEST_ASSERT_TRUE(parseBody(0, m.body, m.len, p));
    TEST_ASSERT_EQUAL_UINT32(24, p.textLen);
    TEST_ASSERT_NULL(p.name);
}

void test_duplicate_ignored_then_expires() {
    const Bytes frame = encodeBody(1, 2, 3, 0, bytesOf("hello")).frame(0);
    Reassembler r;
    Message m;
    TEST_ASSERT_TRUE(feedFrame(r, frame, 0, m));
    assertMessage(m, 1, 2, 3, 0, bytesOf("hello"));
    TEST_ASSERT_FALSE(feedFrame(r, frame, 5000, m));
    TEST_ASSERT_FALSE(feedFrame(r, frame, 10000, m));
    TEST_ASSERT_TRUE(feedFrame(r, frame, 10001, m));
    assertMessage(m, 1, 2, 3, 0, bytesOf("hello"));
}

void test_duplicate_of_multiframe_ignored() {
    const Frames f = encodeBody(1, 2, 3, 0, Bytes(50, 'x'));
    Reassembler r;
    Message m;
    TEST_ASSERT_FALSE(feedFrame(r, f.frame(0), 0, m));
    TEST_ASSERT_FALSE(feedFrame(r, f.frame(1), 0, m));
    TEST_ASSERT_TRUE(feedFrame(r, f.frame(2), 0, m));
    for (size_t i = 0; i < 3; i++) {
        TEST_ASSERT_FALSE(feedFrame(r, f.frame(i), 100, m));
    }
}

void test_incomplete_dropped_after_max_age() {
    const Frames f = encodeBody(1, 2, 3, 0, Bytes(50, 'x'));
    Reassembler r;
    Message m;
    TEST_ASSERT_FALSE(feedFrame(r, f.frame(0), 0, m));
    TEST_ASSERT_FALSE(feedFrame(r, f.frame(1), 9000, m));
    // The first two are forgotten: the last one alone does not complete anything.
    TEST_ASSERT_FALSE(feedFrame(r, f.frame(2), 10001, m));
    TEST_ASSERT_FALSE(feedFrame(r, f.frame(1), 10002, m));
    TEST_ASSERT_TRUE(feedFrame(r, f.frame(0), 10003, m));
    assertMessage(m, 1, 2, 3, 0, Bytes(50, 'x'));
}

void test_interleaved_senders() {
    const Frames a = encodeBody(1, 0x0A, 1, 0, Bytes(30, 'A'));
    const Frames b = encodeBody(1, 0x0B, 1, 0, Bytes(30, 'B'));
    Reassembler r;
    Message m;
    TEST_ASSERT_FALSE(feedFrame(r, a.frame(0), 0, m));
    TEST_ASSERT_FALSE(feedFrame(r, b.frame(0), 1, m));
    TEST_ASSERT_TRUE(feedFrame(r, b.frame(1), 2, m));
    assertMessage(m, 1, 0x0B, 1, 0, Bytes(30, 'B'));
    TEST_ASSERT_TRUE(feedFrame(r, a.frame(1), 3, m));
    assertMessage(m, 1, 0x0A, 1, 0, Bytes(30, 'A'));
}

void test_six_frames_reassemble_in_reverse() {
    Bytes body;
    for (int i = 0; i < 128; i++) {
        body.push_back(static_cast<uint8_t>(i));
    }
    const Frames f = encodeBody(1, 2, 9, 0, body);
    TEST_ASSERT_EQUAL_UINT8(6, f.count);
    Reassembler r;
    Message m;
    for (int i = 5; i > 0; i--) {
        TEST_ASSERT_FALSE(feedFrame(r, f.frame(i), 0, m));
    }
    TEST_ASSERT_TRUE(feedFrame(r, f.frame(0), 0, m));
    assertMessage(m, 1, 2, 9, 0, body);
}

void test_more_than_six_frames_is_ignored() {
    // 15 frames of 22 bytes are 330 bytes: no message of at most 128 bytes, dropped, never stored.
    Reassembler r;
    Message m;
    for (int i = 14; i >= 0; i--) {
        Bytes frame = {3, 1, 2, 0, 9, static_cast<uint8_t>((i << 4) | 15), 0};
        frame.insert(frame.end(), 22, static_cast<uint8_t>('A' + i));
        TEST_ASSERT_FALSE(feedFrame(r, frame, 0, m));
    }
}

void test_invalid_frames_ignored() {
    Reassembler r;
    Message m;
    const Bytes good = encodeBody(1, 2, 3, 0, bytesOf("ok")).frame(0);
    std::vector<Bytes> bad;
    bad.push_back(Bytes());
    bad.push_back(Bytes(good.begin(), good.begin() + 6));
    Bytes b = good;
    b[0] = 0x04;  // wrong marker
    bad.push_back(b);
    b = good;
    b[5] = 0x00;  // total 0
    bad.push_back(b);
    b = good;
    b[5] = 0x21;  // index 2 of 1
    bad.push_back(b);
    b = good;
    b[6] = 0x04;  // unknown kind
    bad.push_back(b);
    b = good;
    b.insert(b.end(), 21, 'x');  // a chunk of 23 bytes: no encoder makes it
    bad.push_back(b);
    for (const Bytes& frame : bad) {
        TEST_ASSERT_FALSE(feedFrame(r, frame, 0, m));
    }
    TEST_ASSERT_FALSE(r.feed(nullptr, 0, 0, m));
    TEST_ASSERT_TRUE(feedFrame(r, good, 0, m));
    assertMessage(m, 1, 2, 3, 0, bytesOf("ok"));
}

void test_inconsistent_frame_of_an_open_message_is_ignored() {
    const Frames f = encodeBody(1, 2, 3, 0, Bytes(30, 'x'));
    Reassembler r;
    Message m;
    TEST_ASSERT_FALSE(feedFrame(r, f.frame(0), 0, m));
    Bytes other = f.frame(1);
    other[1] = 9;  // another group
    TEST_ASSERT_FALSE(feedFrame(r, other, 1, m));
    other = f.frame(1);
    other[6] = 3;  // another kind
    TEST_ASSERT_FALSE(feedFrame(r, other, 1, m));
    TEST_ASSERT_FALSE(feedFrame(r, f.frame(0), 1, m));  // the same index again
    TEST_ASSERT_TRUE(feedFrame(r, f.frame(1), 2, m));
    assertMessage(m, 1, 2, 3, 0, Bytes(30, 'x'));
}

void test_ticks_wrap_around() {
    // millis() wraps at 2^32: the ages are unsigned differences.
    const Bytes frame = encodeBody(1, 2, 3, 0, bytesOf("hello")).frame(0);
    const uint32_t start = 0xFFFFFF00u;
    Reassembler r;
    Message m;
    TEST_ASSERT_TRUE(feedFrame(r, frame, start, m));
    TEST_ASSERT_FALSE(feedFrame(r, frame, start + 5000, m));   // wrapped, 5 s later
    TEST_ASSERT_FALSE(feedFrame(r, frame, start + 10000, m));  // exactly 10 s: still a duplicate
    TEST_ASSERT_TRUE(feedFrame(r, frame, start + 10001, m));

    const Frames f = encodeBody(1, 2, 4, 0, Bytes(30, 'y'));
    TEST_ASSERT_FALSE(feedFrame(r, f.frame(0), start + 20000, m));
    TEST_ASSERT_FALSE(feedFrame(r, f.frame(1), start + 30002, m));  // the first is forgotten
    TEST_ASSERT_TRUE(feedFrame(r, f.frame(0), start + 30003, m));
}

void test_open_messages_oldest_evicted() {
    Reassembler r;
    Message m;
    Frames frames[Reassembler::OPEN_MESSAGES + 1];
    for (size_t i = 0; i <= Reassembler::OPEN_MESSAGES; i++) {
        frames[i] = encodeBody(1, static_cast<uint16_t>(100 + i), 1, 0, Bytes(30, 'a' + i));
        TEST_ASSERT_FALSE(feedFrame(r, frames[i].frame(0), static_cast<uint32_t>(i), m));
    }
    // The first message was evicted by the last one: its second frame completes nothing...
    TEST_ASSERT_FALSE(feedFrame(r, frames[0].frame(1), 50, m));
    // ...and the others complete.
    TEST_ASSERT_TRUE(feedFrame(r, frames[2].frame(1), 51, m));
    assertMessage(m, 1, 102, 1, 0, Bytes(30, 'c'));
}

void test_done_entries_oldest_evicted() {
    Reassembler r;
    Message m;
    const size_t n = Reassembler::DONE_MESSAGES + 1;
    for (size_t i = 0; i < n; i++) {
        const Bytes frame = encodeBody(1, 7, static_cast<uint8_t>(i), 0, bytesOf("z")).frame(0);
        TEST_ASSERT_TRUE(feedFrame(r, frame, static_cast<uint32_t>(i), m));
    }
    // msgid 0 left the table (the oldest): it is given again; msgid 1 is still a duplicate.
    const Bytes first = encodeBody(1, 7, 0, 0, bytesOf("z")).frame(0);
    const Bytes second = encodeBody(1, 7, 1, 0, bytesOf("z")).frame(0);
    TEST_ASSERT_FALSE(feedFrame(r, second, 100, m));
    TEST_ASSERT_TRUE(feedFrame(r, first, 100, m));
}

void test_message_above_128_bytes_is_dropped_once() {
    // 6 full frames hold 132 bytes: built by hand, encode() refuses them.
    std::vector<Bytes> frames;
    for (uint8_t i = 0; i < 6; i++) {
        Bytes f = {MARKER, 1, 9, 0, 5, static_cast<uint8_t>((i << 4) | 6), KIND_STRING};
        f.resize(FRAME_MAX, 'x');
        frames.push_back(f);
    }
    Reassembler r;
    Message m;
    const Frames ours = encodeBody(1, 2, 4, 0, Bytes(30, 'y'));
    TEST_ASSERT_FALSE(feedFrame(r, ours.frame(0), 0, m));
    for (uint32_t round = 0; round < 3; round++) {
        for (const Bytes& f : frames) {
            TEST_ASSERT_FALSE(feedFrame(r, f, round, m));
        }
    }
    // Its repetitions take no place: 3 messages more fit beside ours in the table of 4.
    TEST_ASSERT_FALSE(feedFrame(r, frames[0], 5, m));
    for (uint8_t i = 0; i < Reassembler::OPEN_MESSAGES - 1; i++) {
        TEST_ASSERT_FALSE(feedFrame(r, encodeBody(1, 3, i, 0, Bytes(30, 'z')).frame(0), 6, m));
    }
    TEST_ASSERT_TRUE(feedFrame(r, ours.frame(1), 7, m));
}

void test_reset_forgets_everything() {
    Reassembler r;
    Message m;
    const Frames half = encodeBody(1, 2, 4, 0, Bytes(30, 'y'));
    const Bytes whole = encodeBody(1, 2, 5, 0, bytesOf("z")).frame(0);
    TEST_ASSERT_FALSE(feedFrame(r, half.frame(0), 0, m));
    TEST_ASSERT_TRUE(feedFrame(r, whole, 0, m));
    r.reset();
    TEST_ASSERT_FALSE(feedFrame(r, half.frame(1), 1, m));
    TEST_ASSERT_TRUE(feedFrame(r, whole, 1, m));
}

// ---- body_of / parse_body --------------------------------------------------------------------

bool makeBody(uint8_t kind, const char* name, const Value& v, Bytes& out) {
    uint8_t buffer[MAX_BODY];
    size_t len = 0;
    if (!bodyOf(kind, name, v, buffer, len)) {
        return false;
    }
    out.assign(buffer, buffer + len);
    return true;
}

void test_body_value_kinds() {
    Bytes b;
    TEST_ASSERT_TRUE(makeBody(1, "pi", Value::ofInt(3), b));
    TEST_ASSERT_TRUE(Bytes({'p', 'i', 0, '3'}) == b);
    TEST_ASSERT_TRUE(makeBody(2, "x", Value::ofFloat(1.5), b));
    TEST_ASSERT_TRUE(Bytes({'x', 0, '1', '.', '5'}) == b);
    TEST_ASSERT_TRUE(makeBody(3, "\xC3\xA9", Value::ofText("ok"), b));
    TEST_ASSERT_TRUE(Bytes({0xC3, 0xA9, 0, 'o', 'k'}) == b);
    TEST_ASSERT_TRUE(makeBody(0, nullptr, Value::ofText("h\xC3\xA9"), b));
    TEST_ASSERT_TRUE(Bytes({'h', 0xC3, 0xA9}) == b);

    uint8_t body[MAX_BODY];
    ParsedBody p;
    memcpy(body,
           "x\0"
           "1.5",
           5);
    TEST_ASSERT_TRUE(parseBody(2, body, 5, p));
    TEST_ASSERT_EQUAL_STRING("x", p.name);
    assertSame(1.5, p.floatValue);
    memcpy(body,
           "n\0"
           "-12",
           5);
    TEST_ASSERT_TRUE(parseBody(1, body, 5, p));
    TEST_ASSERT_EQUAL_INT64(-12, p.intValue);
    memcpy(body,
           "t\0"
           "a b",
           5);
    TEST_ASSERT_TRUE(parseBody(3, body, 5, p));
    TEST_ASSERT_EQUAL_STRING("t", p.name);
    TEST_ASSERT_EQUAL_UINT32(3, p.textLen);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("a b", p.text, 3);
    TEST_ASSERT_TRUE(parseBody(3, body, 2, p));  // "t" NUL then nothing
    TEST_ASSERT_EQUAL_UINT32(0, p.textLen);
}

void test_body_of_rejects_bad_input() {
    Bytes b;
    TEST_ASSERT_FALSE(makeBody(4, "n", Value::ofText("v"), b));
    TEST_ASSERT_FALSE(makeBody(255, "n", Value::ofText("v"), b));
    TEST_ASSERT_FALSE(makeBody(2, "n", Value::ofFloat(NAN), b));  // nan and inf are not sent
    TEST_ASSERT_FALSE(makeBody(2, "n", Value::ofFloat(INFINITY), b));
    TEST_ASSERT_FALSE(makeBody(2, "n", Value::ofFloat(-INFINITY), b));
    TEST_ASSERT_FALSE(makeBody(1, nullptr, Value::ofInt(1), b));
    TEST_ASSERT_FALSE(makeBody(2, nullptr, Value::ofFloat(1), b));
    TEST_ASSERT_FALSE(makeBody(3, nullptr, Value::ofText("v"), b));
    TEST_ASSERT_FALSE(makeBody(3, "n", Value::ofText(nullptr), b));
    TEST_ASSERT_FALSE(makeBody(0, nullptr, Value::ofText(nullptr), b));
    // Past the 128 bytes of a message.
    const Bytes big(129, 'x');
    const std::string text(big.begin(), big.end());
    TEST_ASSERT_FALSE(makeBody(0, nullptr, Value::ofText(text.c_str()), b));
    TEST_ASSERT_TRUE(makeBody(0, nullptr, Value::ofText(text.substr(0, 128).c_str()), b));
    TEST_ASSERT_EQUAL_UINT32(128, b.size());
}

// The name of bodyOf is a C string: it cannot hold the NUL that MicroPython's body_of refuses.
void test_parse_body_malformed_gives_false() {
    ParsedBody p;
    auto parse = [&](uint8_t kind, const Bytes& body) {
        return parseBody(kind, body.data(), body.size(), p);
    };
    TEST_ASSERT_FALSE(parse(1, bytesOf("no separator")));
    TEST_ASSERT_FALSE(parse(2, bytesOf("x")));
    TEST_ASSERT_FALSE(parse(3, Bytes()));
    TEST_ASSERT_FALSE(parse(1, Bytes({'n', 0, 'a', 'b', 'c'})));
    TEST_ASSERT_FALSE(parse(1, Bytes({'n', 0, '1', '.', '5'})));
    TEST_ASSERT_FALSE(parse(2, Bytes({'n', 0, 'a', 'b', 'c'})));
    TEST_ASSERT_FALSE(parse(2, Bytes({'n', 0})));
    TEST_ASSERT_FALSE(parse(1, Bytes({'n', 0})));
    TEST_ASSERT_FALSE(parse(0, Bytes({0xFF, 0xFE})));
    TEST_ASSERT_FALSE(parse(3, Bytes({'n', 0, 0xC3})));
    TEST_ASSERT_FALSE(parse(1, Bytes({0xC3, 0, '1'})));
    TEST_ASSERT_FALSE(parse(4, Bytes({'n', 0, '1'})));
    TEST_ASSERT_FALSE(parse(255, Bytes({'n', 0, '1'})));
    TEST_ASSERT_FALSE(parse(0, Bytes({0xC0, 0x80})));        // overlong NUL
    TEST_ASSERT_FALSE(parse(0, Bytes({0xED, 0xA0, 0x80})));  // a surrogate
    TEST_ASSERT_FALSE(parse(1, Bytes({'n', 0,   '9', '9', '9', '9', '9', '9', '9', '9', '9', '9',
                                      '9', '9', '9', '9', '9', '9', '9', '9', '9', '9', '9'})));
    TEST_ASSERT_FALSE(parse(0, Bytes(129, 'x')));  // more than a message holds
    TEST_ASSERT_FALSE(parseBody(0, nullptr, 3, p));
    // A kind 0 text may hold a NUL: it is text.
    TEST_ASSERT_TRUE(parse(0, Bytes({'a', 0, 'b'})));
    TEST_ASSERT_EQUAL_UINT32(3, p.textLen);
}

void test_float_text_is_percent_g() {
    const struct {
        double value;
        const char* text;
    } cases[] = {
        {0.0, "0"},
        {-0.0, "-0"},
        {1.0, "1"},
        {100000.0, "100000"},
        {1000000.0, "1e+06"},
        {123456.0, "123456"},
        {1234567.0, "1.23457e+06"},
        {0.0001, "0.0001"},
        {0.00001, "1e-05"},
        {-0.25, "-0.25"},
        {3.14159265, "3.14159"},
        {1e100, "1e+100"},
        {1e-100, "1e-100"},
        {0.1, "0.1"},
        {2.5e-7, "2.5e-07"},
        {999999.5, "1e+06"},
        {99999.95, "99999.9"},
        {1.0 / 3.0, "0.333333"},
        {NAN, "nan"},
        {INFINITY, "inf"},
        {-INFINITY, "-inf"},
        {-1.5e30, "-1.5e+30"},
    };
    for (const auto& c : cases) {
        char got[32];
        const size_t n = formatG(c.value, got, sizeof(got));
        TEST_ASSERT_EQUAL_STRING(c.text, got);  // what Python's "%g" writes
        TEST_ASSERT_EQUAL_UINT32(strlen(c.text), n);
        char expected[32];
        snprintf(expected, sizeof(expected), "%g", c.value);
        TEST_ASSERT_EQUAL_STRING(expected, got);  // and the host C library
    }
}

void test_float_text_sweep_matches_printf() {
    uint32_t state = 12345;
    int mismatches = 0;
    for (int i = 0; i < 20000; i++) {
        state = state * 1664525u + 1013904223u;
        const uint32_t hi = state;
        state = state * 1664525u + 1013904223u;
        const double mantissa = (hi >> 8) / 16777216.0 + (state >> 8) / 281474976710656.0;
        const int exponent = static_cast<int>((state >> 3) % 80) - 40;
        const double value = (state & 1 ? -1.0 : 1.0) * mantissa * pow(10.0, exponent);
        char expected[32];
        char got[32];
        snprintf(expected, sizeof(expected), "%g", value);
        formatG(value, got, sizeof(got));
        if (strcmp(expected, got) != 0) {
            mismatches++;
        }
    }
    TEST_ASSERT_EQUAL_INT(0, mismatches);
}

void test_int_text_extremes() {
    Bytes b;
    TEST_ASSERT_TRUE(makeBody(1, "i", Value::ofInt(INT64_MIN), b));
    TEST_ASSERT_TRUE(bytesOf("i") == Bytes(b.begin(), b.begin() + 1));
    TEST_ASSERT_TRUE(Bytes({0}) == Bytes(b.begin() + 1, b.begin() + 2));
    TEST_ASSERT_TRUE(bytesOf("-9223372036854775808") == Bytes(b.begin() + 2, b.end()));
    TEST_ASSERT_TRUE(makeBody(1, "i", Value::ofInt(INT64_MAX), b));
    TEST_ASSERT_TRUE(bytesOf("9223372036854775807") == Bytes(b.begin() + 2, b.end()));
    ParsedBody p;
    TEST_ASSERT_TRUE(parseBody(1, b.data(), b.size(), p));
    TEST_ASSERT_TRUE(p.intValue == INT64_MAX);
    const Bytes over = bytesWithNul("i", "9223372036854775808");
    TEST_ASSERT_FALSE(parseBody(1, over.data(), over.size(), p));
    const Bytes under = bytesWithNul("i", "-9223372036854775809");
    TEST_ASSERT_FALSE(parseBody(1, under.data(), under.size(), p));
}

void test_parse_body_non_finite_float_is_malformed() {
    const char* texts[] = {"nan", "NaN", "inf", "-inf", "+inf", "Infinity", "-infinity", "1e999"};
    for (const char* t : texts) {
        Bytes body = {'x', 0};
        body.insert(body.end(), t, t + strlen(t));
        ParsedBody p;
        TEST_ASSERT_FALSE_MESSAGE(parseBody(KIND_FLOAT, body.data(), body.size(), p), t);
    }
    const Bytes ok = {'x', 0, '1', '.', '5'};
    ParsedBody p;
    TEST_ASSERT_TRUE(parseBody(KIND_FLOAT, ok.data(), ok.size(), p));
}

void test_body_vectors() {
    using namespace radio_msg_vectors;
    for (size_t i = 0; i < BODY_CASE_COUNT; i++) {
        const BodyCase& c = BODY_CASES[i];
        const Bytes expected = fromHex(c.bodyHex);
        Value v;
        if (c.kind == KIND_INT) {
            v = Value::ofInt(c.intValue);
        } else if (c.kind == KIND_FLOAT) {
            v = Value::ofFloat(c.floatValue);
        } else {
            v = Value::ofText(c.textValue);
        }
        Bytes body;
        TEST_ASSERT_TRUE_MESSAGE(makeBody(c.kind, c.name, v, body), c.bodyHex);
        TEST_ASSERT_TRUE_MESSAGE(expected == body, c.bodyHex);

        ParsedBody p;
        TEST_ASSERT_TRUE_MESSAGE(parseBody(c.kind, expected.data(), expected.size(), p), c.bodyHex);
        if (c.name == nullptr) {
            TEST_ASSERT_NULL(p.name);
        } else {
            TEST_ASSERT_EQUAL_STRING(c.name, p.name);
        }
        if (c.kind == KIND_INT) {
            TEST_ASSERT_EQUAL_INT64(c.intValue, p.intValue);
        } else if (c.kind == KIND_FLOAT) {
            char text[32];
            snprintf(text, sizeof(text), "%g", c.floatValue);
            assertSame(strtod(text, nullptr), p.floatValue);
        } else {
            TEST_ASSERT_EQUAL_UINT32(strlen(c.textValue), p.textLen);
            if (p.textLen > 0) {
                TEST_ASSERT_EQUAL_UINT8_ARRAY(c.textValue, p.text, p.textLen);
            }
        }
    }
}

// ---- frame vectors ---------------------------------------------------------------------------

void test_vectors() {
    using namespace radio_msg_vectors;
    for (size_t i = 0; i < FRAME_CASE_COUNT; i++) {
        const FrameCase& c = FRAME_CASES[i];
        const Bytes body = fromHex(c.bodyHex);
        const Frames f = encodeBody(c.group, c.sender, c.msgid, c.kind, body);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(c.frameCount, f.count, c.name);
        for (size_t k = 0; k < c.frameCount; k++) {
            TEST_ASSERT_TRUE_MESSAGE(fromHex(c.framesHex[k]) == f.frame(k), c.name);
        }
        Reassembler r;
        Message m;
        bool done = false;
        for (size_t k = c.frameCount; k > 0; k--) {
            done = feedFrame(r, f.frame(k - 1), 0, m);
        }
        TEST_ASSERT_TRUE_MESSAGE(done, c.name);
        assertMessage(m, c.group, c.sender, c.msgid, c.kind, body);
    }
}

void test_vectors_cover_extremes() {
    using namespace radio_msg_vectors;
    bool one = false, six = false, empty = false;
    for (size_t i = 0; i < FRAME_CASE_COUNT; i++) {
        one |= FRAME_CASES[i].frameCount == 1;
        six |= FRAME_CASES[i].frameCount == 6;
        empty |= FRAME_CASES[i].bodyHex[0] == '\0';
    }
    TEST_ASSERT_TRUE(FRAME_CASE_COUNT >= 6 && one && six && empty);
}

void test_no_dynamic_allocation_in_the_codec() {
    // The codec itself: the loop below runs it with the counter on (the std::vector helpers of
    // the tests are kept out of it).
    uint8_t frames[MAX_FRAMES][FRAME_MAX];
    uint8_t lens[MAX_FRAMES];
    uint8_t body[MAX_BODY];
    memset(body, 'q', sizeof(body));
    Reassembler r;
    Message m;
    allocations = 0;
    for (uint32_t round = 0; round < 50; round++) {
        const uint8_t n = encode(1, 2, static_cast<uint8_t>(round), 0, body, 100, frames, lens);
        for (uint8_t i = 0; i < n; i++) {
            r.feed(frames[i], lens[i], round * 1000, m);
        }
        uint8_t out[MAX_BODY];
        size_t len = 0;
        bodyOf(2, "x", Value::ofFloat(round * 0.37), out, len);
        ParsedBody p;
        parseBody(2, out, len, p);
    }
    TEST_ASSERT_EQUAL_INT(0, allocations);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_encode_short);
    RUN_TEST(test_encode_splits_22);
    RUN_TEST(test_empty_body_is_one_frame);
    RUN_TEST(test_too_long);
    RUN_TEST(test_encode_rejects_bad_kind_and_null_body);
    RUN_TEST(test_encode_accepts_range_limits);
    RUN_TEST(test_roundtrip_utf8_split);
    RUN_TEST(test_duplicate_ignored_then_expires);
    RUN_TEST(test_duplicate_of_multiframe_ignored);
    RUN_TEST(test_incomplete_dropped_after_max_age);
    RUN_TEST(test_interleaved_senders);
    RUN_TEST(test_six_frames_reassemble_in_reverse);
    RUN_TEST(test_more_than_six_frames_is_ignored);
    RUN_TEST(test_invalid_frames_ignored);
    RUN_TEST(test_inconsistent_frame_of_an_open_message_is_ignored);
    RUN_TEST(test_ticks_wrap_around);
    RUN_TEST(test_open_messages_oldest_evicted);
    RUN_TEST(test_done_entries_oldest_evicted);
    RUN_TEST(test_message_above_128_bytes_is_dropped_once);
    RUN_TEST(test_reset_forgets_everything);
    RUN_TEST(test_body_value_kinds);
    RUN_TEST(test_body_of_rejects_bad_input);
    RUN_TEST(test_parse_body_malformed_gives_false);
    RUN_TEST(test_float_text_is_percent_g);
    RUN_TEST(test_float_text_sweep_matches_printf);
    RUN_TEST(test_int_text_extremes);
    RUN_TEST(test_parse_body_non_finite_float_is_malformed);
    RUN_TEST(test_body_vectors);
    RUN_TEST(test_vectors);
    RUN_TEST(test_vectors_cover_extremes);
    RUN_TEST(test_no_dynamic_allocation_in_the_codec);
    return UNITY_END();
}
