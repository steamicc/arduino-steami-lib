// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the settings: the bridge on the bus of CODAL, and std::string for the name. The
// settings themselves are tested in tests/native/test_steami_config.

#include <SteamiConfig.h>
#include <SteamiDaplinkBridge.h>
#include <unity.h>

#include <memory>
#include <string>

#include "FakeCodal.h"
#include "FakeDaplinkBridge.h"

using codal::fakeTimer;

static codal::STM32I2C i2c;
static FakeDaplinkBridge firmware;
static std::unique_ptr<SteamiDaplinkBridge> bridge;
static std::unique_ptr<SteamiConfig> config;

void setUp() {
    config.reset();
    bridge.reset();
    fakeTimer = codal::FakeTimer();
    firmware = FakeDaplinkBridge();
    i2c = codal::STM32I2C();
    i2c.attachDevice(DAPLINK_BRIDGE_DEFAULT_ADDR, &firmware);
    bridge = std::make_unique<SteamiDaplinkBridge>(i2c);
    config = std::make_unique<SteamiConfig>(*bridge);
}
void tearDown() {
    config.reset();
    bridge.reset();
}

static std::string zoneText() {
    std::string text;
    for (uint8_t byte : firmware.zone) {
        if (byte == 0xFF) {
            break;
        }
        text += static_cast<char>(byte);
    }
    return text;
}

void test_begin_finds_the_config_zone() {
    TEST_ASSERT_TRUE(config->begin());
    TEST_ASSERT_TRUE(config->load());
    TEST_ASSERT_TRUE(config->isEmpty());
}

void test_an_old_firmware_gets_no_config_command() {
    firmware.legacyFirmware = true;
    TEST_ASSERT_FALSE(config->begin());
    TEST_ASSERT_FALSE(config->load());
    config->setBootCount(1);
    TEST_ASSERT_FALSE(config->save());
    TEST_ASSERT_TRUE(config->lastSaveError() == SteamiConfig::SaveError::NO_CONFIG_ZONE);
    TEST_ASSERT_EQUAL(0, firmware.configCommandsOnLegacy);
}

// The same zone as a sketch or MicroPython: a board keeps its settings from one to the other.
void test_the_text_is_the_one_of_arduino() {
    config->setBoardRevision(131);
    config->setBoardName("STeaMi-01");
    TEST_ASSERT_TRUE(config->setTemperatureCalibration("bme280", 1.0f, -4.7f));
    config->setMicrophoneCalibration(0.0078125f);
    config->setBootCount(42);
    TEST_ASSERT_TRUE(config->save());
    TEST_ASSERT_EQUAL_STRING(
        "{\"rev\":131,\"name\":\"STeaMi-01\",\"tc\":{\"bme\":{\"g\":1,\"o\":-4.7}},"
        "\"mi\":{\"o\":0.007813},\"bc\":42}",
        zoneText().c_str());
}

void test_a_name_of_600_characters() {
    const std::string longName(600, 'n');
    config->setBoardName(longName.c_str());
    config->setBootCount(7);
    TEST_ASSERT_TRUE(config->save());

    SteamiConfig reloaded(*bridge);
    TEST_ASSERT_TRUE(reloaded.load());
    std::string name;
    uint32_t count = 0;
    TEST_ASSERT_TRUE(reloaded.boardName(name));
    TEST_ASSERT_TRUE(name == longName);
    TEST_ASSERT_TRUE(reloaded.bootCount(count));
    TEST_ASSERT_EQUAL(7, count);
}

void test_too_large_settings_leave_the_zone() {
    firmware.store("{\"bc\":1}");
    config->setBoardName(std::string(STEAMI_CONFIG_MAX_SIZE, 'n').c_str());
    TEST_ASSERT_FALSE(config->save());
    TEST_ASSERT_TRUE(config->lastSaveError() == SteamiConfig::SaveError::TOO_LARGE);
    TEST_ASSERT_EQUAL_STRING("{\"bc\":1}", zoneText().c_str());
}

void test_a_failed_write_is_reported() {
    firmware.failConfigWrites = true;
    config->setBootCount(1);
    TEST_ASSERT_FALSE(config->save());
    TEST_ASSERT_TRUE(config->lastSaveError() == SteamiConfig::SaveError::WRITE_FAILED);
    TEST_ASSERT_TRUE(SteamiConfig::saveErrorMayHaveEmptiedZone(config->lastSaveError()));

    firmware.failConfigWrites = false;
    TEST_ASSERT_TRUE(config->save());
    TEST_ASSERT_EQUAL_STRING("{\"bc\":1}", zoneText().c_str());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_begin_finds_the_config_zone);
    RUN_TEST(test_an_old_firmware_gets_no_config_command);
    RUN_TEST(test_the_text_is_the_one_of_arduino);
    RUN_TEST(test_a_name_of_600_characters);
    RUN_TEST(test_too_large_settings_leave_the_zone);
    RUN_TEST(test_a_failed_write_is_reported);
    return UNITY_END();
}
