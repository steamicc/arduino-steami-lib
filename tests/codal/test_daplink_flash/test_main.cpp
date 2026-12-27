// SPDX-License-Identifier: GPL-3.0-or-later

// The user file on CODAL: several fibers on one bridge. The driver itself is tested in
// tests/native/test_daplink_flash.

#include <SteamiDaplinkFlash.h>
#include <unity.h>

#include <cstring>
#include <string>

#include "FakeDaplinkBridge.h"
#include "FakeFibers.h"

using codal::fakeTimer;

static codal::STM32I2C i2c;
static FakeDaplinkBridge firmware;

void setUp() {
    fakeTimer = codal::FakeTimer();
    i2c = codal::STM32I2C();
    firmware = FakeDaplinkBridge();
    firmware.versionFirmware = true;
    i2c.attachDevice(DAPLINK_BRIDGE_DEFAULT_ADDR, &firmware);
}
void tearDown() {}

static std::string file() {
    const auto bytes = firmware.file();
    return std::string(bytes.begin(), bytes.end());
}

// Longer than one frame of the bridge.
static std::string line(char letter) {
    return std::string(70, letter);
}

void test_a_file() {
    SteamiDaplinkBridge bridge(i2c);
    SteamiDaplinkFlash flash(bridge);
    TEST_ASSERT_TRUE(flash.begin());
    TEST_ASSERT_TRUE(flash.setFilename("DATA", "CSV"));
    SteamiDaplinkFlash::Filename name;
    TEST_ASSERT_TRUE(flash.getFilename(name));
    TEST_ASSERT_EQUAL_STRING("DATA", name.name);
    TEST_ASSERT_EQUAL_STRING("CSV", name.ext);

    TEST_ASSERT_EQUAL(4, flash.writeLine("a;b"));
    uint8_t read[16];
    TEST_ASSERT_EQUAL(4, flash.read(read, sizeof(read)));
    TEST_ASSERT_EQUAL_MEMORY("a;b\n", read, 4);
    TEST_ASSERT_TRUE(flash.clearFlash());
    TEST_ASSERT_EQUAL(0, flash.read(read, sizeof(read)));
}

void test_the_lines_of_two_fibers_do_not_mix() {
    SteamiDaplinkBridge bridge(i2c);
    SteamiDaplinkFlash flash(bridge);
    size_t written = 0;
    // The first to write asks at odd times, and the bridge is ready at even ones: without a lock,
    // the second would come in after the first frame.
    const auto writer = [&](char letter, unsigned long start) {
        codal::fiber_sleep(start);
        for (int i = 0; i < 3; i++) {
            written += flash.writeLine(line(letter).c_str());
        }
    };
    FakeFibers::run({[&] { writer('a', 1); }, [&] { writer('b', 2); }});
    TEST_ASSERT_EQUAL(6 * 71, written);

    const std::string all = file();
    TEST_ASSERT_EQUAL(6 * 71, all.size());
    int a = 0;
    int b = 0;
    for (size_t at = 0; at < all.size(); at += 71) {
        a += all.substr(at, 71) == line('a') + "\n" ? 1 : 0;
        b += all.substr(at, 71) == line('b') + "\n" ? 1 : 0;
    }
    TEST_ASSERT_EQUAL(3, a);
    TEST_ASSERT_EQUAL(3, b);
}

void test_the_name_and_the_content_read_by_two_fibers() {
    SteamiDaplinkBridge bridge(i2c);
    SteamiDaplinkFlash flash(bridge);
    TEST_ASSERT_TRUE(flash.setFilename("DATA", "CSV"));
    const std::string text(600, 'x');
    firmware.storeFile(text.c_str());

    uint8_t read[1024];
    size_t length = 0;
    bool reading = true;
    int names = 0;
    int wrong = 0;
    FakeFibers::run({
        [&] {
            length = flash.read(read, sizeof(read));
            reading = false;
        },
        [&] {
            while (reading) {
                SteamiDaplinkFlash::Filename name;
                const bool ok = flash.getFilename(name);
                names++;
                wrong += ok && strcmp(name.name, "DATA") == 0 ? 0 : 1;
                codal::fiber_sleep(1);
            }
        },
    });
    TEST_ASSERT_EQUAL(text.size(), length);
    TEST_ASSERT_EQUAL_MEMORY(text.data(), read, text.size());
    TEST_ASSERT_GREATER_THAN(0, names);
    TEST_ASSERT_EQUAL(0, wrong);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_a_file);
    RUN_TEST(test_the_lines_of_two_fibers_do_not_mix);
    RUN_TEST(test_the_name_and_the_content_read_by_two_fibers);
    return UNITY_END();
}
