// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of SteamiRadio: CodalBle.cpp over a radio with the rules of the wireless stack.
// tests/native/test_steami_radio covers the class itself.

#include <HCI_SharedMemory.h>
#include <STeaMi.h>
#include <SteamiPlatform.h>
#include <SteamiRadio.h>
#include <unity.h>

#include <memory>
#include <string>
#include <vector>

#include "FakeFibers.h"

using Bytes = std::vector<uint8_t>;

// Unique ID of a V1c: its name with MicroPython and Arduino is STeaMi-2C72.
void steamiUniqueId(uint8_t id[STEAMI_UNIQUE_ID_SIZE]) {
    const uint8_t uid[] = {0x1c, 0x00, 0x2c, 0x00, 0x15, 0x50, 0x30, 0x4e, 0x43, 0x35, 0x37, 0x20};
    std::copy(std::begin(uid), std::end(uid), id);
}

static std::unique_ptr<codal::STeaMi> steami;
static std::unique_ptr<SteamiRadio> radio;

void setUp() {
    if (radio) {
        radio->end();
    }
    steami.reset();  // first: its end forgets the default device
    steami = std::make_unique<codal::STeaMi>();
    radio = std::make_unique<SteamiRadio>();
}
void tearDown() {}

static void run(uint32_t ms) {
    for (uint32_t i = 0; i < ms; i++) {
        codal::fiber_sleep(1);
        radio->update();
    }
}

static Bytes field(uint8_t type, const Bytes& data) {
    Bytes f = {static_cast<uint8_t>(data.size() + 1), type};
    f.insert(f.end(), data.begin(), data.end());
    return f;
}

static Bytes named(const std::string& name) {
    return field(0x09, Bytes(name.begin(), name.end()));
}

static Bytes operator+(Bytes a, const Bytes& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

// First: the radio starts once in a program.
static void test_without_the_wireless_stack() {
    fakeRadio.installed = false;
    TEST_ASSERT_FALSE(radio->begin());
    TEST_ASSERT_EQUAL_STRING("no answer", radio->error());
    TEST_ASSERT_FALSE(radio->send("hello"));
    TEST_ASSERT_EQUAL_STRING("", radio->name().c_str());
    fakeRadio.installed = true;
}

static void test_starts_with_a_static_random_address() {
    TEST_ASSERT_TRUE(radio->begin());
    TEST_ASSERT_EQUAL_HEX8(0xC0, fakeRadio.address[5] & 0xC0);
    TEST_ASSERT_EQUAL_STRING("STeaMi-2C72", radio->name().c_str());
}

static void test_advertises_without_connection() {
    TEST_ASSERT_TRUE(radio->advertise(300));
    TEST_ASSERT_TRUE(fakeRadio.advertising);
    TEST_ASSERT_TRUE(fakeRadio.ownRandomAddress);
    TEST_ASSERT_TRUE(fakeRadio.type == AdvertisingType::ADV_NONCONN_IND);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, fakeRadio.interval);
    const Bytes expected = named("STeaMi-2C72") + field(0xFF, {0x2C, 0x01});
    TEST_ASSERT_EQUAL_size_t(expected.size(), fakeRadio.data.size());
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected.data(), fakeRadio.data.data(), expected.size());

    TEST_ASSERT_TRUE(radio->advertise(301));  // while it advertises
    TEST_ASSERT_EQUAL_HEX8(0x2D, fakeRadio.data[expected.size() - 2]);
    radio->stopAdvertising();
    TEST_ASSERT_FALSE(fakeRadio.advertising);
    TEST_ASSERT_EQUAL_INT(0, fakeRadio.refused);
}

static void test_hears_the_other_boards() {
    radio->listen();
    TEST_ASSERT_TRUE(fakeRadio.scanning);
    TEST_ASSERT_TRUE(fakeRadio.active);
    TEST_ASSERT_FALSE(fakeRadio.filtersDuplicates);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, fakeRadio.window);

    fakeRadio.hear(3, 5, named("Other") + field(0xFF, {0xFE, 0xFF}), -48);
    run(1);
    TEST_ASSERT_TRUE(radio->heard("Other"));
    TEST_ASSERT_TRUE(radio->heard("c0:01:02:03:04:05"));
    TEST_ASSERT_EQUAL_INT(-48, radio->rssi("Other"));
    TEST_ASSERT_EQUAL_INT(-2, radio->value("Other"));
}

// The name of a phone is often in its scan response.
static void test_joins_the_scan_response() {
    radio->listen();
    fakeRadio.hear(0, 7, field(0xFF, {42}));
    run(1);
    TEST_ASSERT_FALSE(radio->heard("c0:01:02:03:04:07"));
    fakeRadio.hear(4, 8, named("Stranger"));  // the answer to nothing
    fakeRadio.hear(4, 7, named("Phone"));
    run(1);
    TEST_ASSERT_EQUAL_INT(42, radio->value("Phone"));
    TEST_ASSERT_FALSE(radio->heard("Stranger"));
}

static void test_many_devices_wait_for_their_response() {
    radio->listen();
    for (uint8_t i = 0; i < 20; i++) {
        fakeRadio.hear(2, i, field(0xFF, {i}));
    }
    fakeRadio.hear(4, 0, named("First"));
    fakeRadio.hear(4, 19, named("Last"));
    run(1);
    TEST_ASSERT_FALSE(radio->heard("First"));  // its advertisement made room for the others
    TEST_ASSERT_EQUAL_INT(19, radio->value("Last"));
}

static void test_ignores_the_malformed_events() {
    radio->listen();
    fakeRadio.event(0x3E, {});
    fakeRadio.event(0x3E, {0x02});
    fakeRadio.event(0x3E, {0x02, 1, 3, 1, 1, 2, 3, 4, 5, 0xC0, 200, 1, 2});  // 200 bytes announced
    fakeRadio.event(0x3E, {0x02, 1, 3, 1, 1, 2, 3, 4, 5, 0xC0, 2, 1, 2});    // no RSSI
    fakeRadio.event(0x05, {0, 1, 0, 0x13});
    fakeRadio.event(0xFF, Bytes(255, 7));
    fakeRadio.hear(3, 9, named("After"));
    run(1);
    SteamiString names[SteamiRadio::MAX_DEVICES];
    TEST_ASSERT_EQUAL_INT(1, radio->devices(names, SteamiRadio::MAX_DEVICES));
    TEST_ASSERT_EQUAL_STRING("After", names[0].c_str());
}

static void test_receives_a_message() {
    SteamiRadioMessage m;
    TEST_ASSERT_FALSE(radio->receive(m));  // it starts to listen
    uint8_t frames[steami_radio_msg::MAX_FRAMES][steami_radio_msg::FRAME_MAX];
    uint8_t lens[steami_radio_msg::MAX_FRAMES];
    const std::string body = std::string("light") + '\0' + "250 and a text long enough for 2";
    const uint8_t n = steami_radio_msg::encode(0, 0xBEEF, 1, steami_radio_msg::KIND_TEXT,
                                               reinterpret_cast<const uint8_t*>(body.data()),
                                               body.size(), frames, lens);
    TEST_ASSERT_EQUAL_UINT8(2, n);
    for (int round = 0; round < 3; round++) {
        for (uint8_t i = 0; i < n; i++) {
            fakeRadio.hear(3, 5, field(0xFF, Bytes(frames[i], frames[i] + lens[i])));
        }
    }
    TEST_ASSERT_TRUE(radio->receive(m));
    TEST_ASSERT_EQUAL_STRING("light", m.name.c_str());
    TEST_ASSERT_EQUAL_STRING("250 and a text long enough for 2", m.value.c_str());
    TEST_ASSERT_EQUAL_STRING("BEEF", m.sender.c_str());
    TEST_ASSERT_FALSE(radio->receive(m));
}

static void test_sends_then_listens_again() {
    radio->listen();
    TEST_ASSERT_TRUE(radio->sendValue("t", 21));
    TEST_ASSERT_EQUAL_HEX8(0xFF, fakeRadio.data[1]);
    TEST_ASSERT_EQUAL_HEX8(steami_radio_msg::MARKER, fakeRadio.data[2]);
    TEST_ASSERT_FALSE(fakeRadio.advertising);
    TEST_ASSERT_TRUE(fakeRadio.scanning);
}

// The stack does not advertise and scan at once: nothing it refuses, whatever the turns.
static void test_advertises_and_listens_in_turn() {
    radio->advertise(1);
    radio->listen();
    int advertising = 0, scanning = 0;
    for (int i = 0; i < 5000; i++) {
        run(1);
        TEST_ASSERT_FALSE(fakeRadio.advertising && fakeRadio.scanning);
        advertising += fakeRadio.advertising ? 1 : 0;
        scanning += fakeRadio.scanning ? 1 : 0;
    }
    TEST_ASSERT_GREATER_THAN(1500, advertising);
    TEST_ASSERT_GREATER_THAN(1500, scanning);
    TEST_ASSERT_EQUAL_INT(0, fakeRadio.refused);
}

// Two fibers send, a third one serves the radio: each message goes out whole, three times over.
static void test_two_fibers_send_one_after_the_other() {
    radio->listen();
    run(400);
    fakeRadio.sent.clear();
    bool first = false, second = false;
    int left = 2;
    FakeFibers::run({[&] {
                         first = radio->send("a text of more than one frame");
                         left--;
                     },
                     [&] {
                         second = radio->send("b");
                         left--;
                     },
                     [&] {
                         while (left > 0) {
                             radio->update();
                             codal::fiber_sleep(5);
                         }
                     }});
    TEST_ASSERT_TRUE(first && second);
    TEST_ASSERT_EQUAL_size_t(3 * 2 + 3, fakeRadio.sent.size());
    const uint8_t id = fakeRadio.sent[0][6];
    for (size_t i = 0; i < 9; i++) {
        TEST_ASSERT_EQUAL_HEX8(static_cast<uint8_t>(i < 6 ? id : id + 1), fakeRadio.sent[i][6]);
    }
    TEST_ASSERT_EQUAL_INT(0, fakeRadio.refused);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_without_the_wireless_stack);
    RUN_TEST(test_starts_with_a_static_random_address);
    RUN_TEST(test_advertises_without_connection);
    RUN_TEST(test_hears_the_other_boards);
    RUN_TEST(test_joins_the_scan_response);
    RUN_TEST(test_many_devices_wait_for_their_response);
    RUN_TEST(test_ignores_the_malformed_events);
    RUN_TEST(test_receives_a_message);
    RUN_TEST(test_sends_then_listens_again);
    RUN_TEST(test_advertises_and_listens_in_turn);
    RUN_TEST(test_two_fibers_send_one_after_the_other);
    return UNITY_END();
}
