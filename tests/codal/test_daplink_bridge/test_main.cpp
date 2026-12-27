// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the DAPLink bridge: the bus, and several fibers on one bridge. The driver
// itself is tested in tests/native/test_daplink_bridge.

#include <SteamiDaplinkBridge.h>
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
    firmware.release = 5;
    firmware.date = 20261129;
    i2c.attachDevice(DAPLINK_BRIDGE_DEFAULT_ADDR, &firmware);
}
void tearDown() {}

// Longer than one read of the bridge.
static std::string longText() {
    std::string text;
    while (text.size() < 700) {
        text += static_cast<char>('A' + text.size() % 23);
    }
    return text;
}

void test_begin() {
    SteamiDaplinkBridge bridge(i2c);
    TEST_ASSERT_TRUE(bridge.begin());
    TEST_ASSERT_EQUAL_HEX8(DAPLINK_BRIDGE_WHO_AM_I, bridge.deviceId());
}

void test_an_absent_bridge() {
    codal::STM32I2C empty;
    SteamiDaplinkBridge bridge(empty);
    TEST_ASSERT_FALSE(bridge.begin());
    TEST_ASSERT_TRUE(bridge.busy());
}

void test_the_version() {
    SteamiDaplinkBridge bridge(i2c);
    char name[24];
    TEST_ASSERT_TRUE(bridge.firmwareReleaseName(name, sizeof(name)));
    TEST_ASSERT_EQUAL_STRING("2026-11-29.5", name);
}

void test_the_config_comes_back() {
    SteamiDaplinkBridge bridge(i2c);
    const std::string text = longText();
    TEST_ASSERT_TRUE(bridge.clearConfig());
    TEST_ASSERT_TRUE(bridge.writeConfig(text.c_str()));
    uint8_t read[1024];
    TEST_ASSERT_EQUAL(text.size(), bridge.readConfig(read, sizeof(read)));
    TEST_ASSERT_EQUAL_MEMORY(text.data(), read, text.size());
}

void test_two_fibers_do_not_mix_their_commands() {
    SteamiDaplinkBridge bridge(i2c);
    const std::string text = longText();
    firmware.store(text.c_str());

    uint8_t read[1024];
    size_t length = 0;
    bool reading = true;
    int versions = 0;
    int wrong = 0;
    FakeFibers::run({
        [&] {
            length = bridge.readConfig(read, sizeof(read));
            reading = false;
        },
        [&] {
            while (reading) {
                SteamiDaplinkVersion version = {0, 0};
                const bool ok = bridge.firmwareVersion(version);
                versions++;
                wrong += ok && version.release == 5 && version.date == 20261129 ? 0 : 1;
                codal::fiber_sleep(1);
            }
        },
    });
    TEST_ASSERT_EQUAL(text.size(), length);
    TEST_ASSERT_EQUAL_MEMORY(text.data(), read, text.size());
    TEST_ASSERT_GREATER_THAN(0, versions);
    TEST_ASSERT_EQUAL(0, wrong);
}

void test_the_other_fibers_run_during_a_command() {
    SteamiDaplinkBridge bridge(i2c);
    bool writing = true;
    bool written = false;
    int turns = 0;
    FakeFibers::run({
        [&] {
            written = bridge.writeConfig(longText().c_str());
            writing = false;
        },
        [&] {
            while (writing) {
                turns++;
                codal::fiber_sleep(1);
            }
        },
    });
    TEST_ASSERT_TRUE(written);
    TEST_ASSERT_GREATER_THAN(500, turns);
}

void test_the_bridge_is_free_after_a_failure() {
    SteamiDaplinkBridge bridge(i2c);
    firmware.failConfigWrites = true;
    TEST_ASSERT_FALSE(bridge.writeConfig("lost"));
    bool ok = false;
    FakeFibers::run({[&] { ok = bridge.begin(); }});
    TEST_ASSERT_TRUE(ok);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_begin);
    RUN_TEST(test_an_absent_bridge);
    RUN_TEST(test_the_version);
    RUN_TEST(test_the_config_comes_back);
    RUN_TEST(test_two_fibers_do_not_mix_their_commands);
    RUN_TEST(test_the_other_fibers_run_during_a_command);
    RUN_TEST(test_the_bridge_is_free_after_a_failure);
    return UNITY_END();
}
