// SPDX-License-Identifier: GPL-3.0-or-later

/*
 * Hardware unit tests for SteamiConfig on a real STeaMi.
 *
 * These tests write to the DAPLink persistent configuration zone. The
 * zone content is saved before the first test and written back after the
 * last one, so the board keeps its own configuration.
 *
 * After each save() and after the final restore, the suite prints every
 * exchange with the bridge (TRACE lines) and what the zone then holds
 * (ZONE lines). LOST is a read that gave no byte. With a firmware that
 * announces its version, a STATUS without bit 0 (0x00, 0x80) is not a
 * real status.
 */

#include <Arduino.h>
#include <SteamiBoard.h>
#include <SteamiConfig.h>
#include <SteamiDaplinkBridge.h>
#include <unity.h>

#include "TracingWire.h"
#include "config_zone_backup.h"

TracingWire tracedWire([]() -> TwoWire& { return Steami.wire(); });
SteamiDaplinkBridge bridge(tracedWire);
SteamiConfig config(bridge);
ConfigZoneBackup backup;

static void printZone(const char* title, const ConfigZoneBackup& zone) {
    Serial.printf("ZONE %s: %u bytes: ", title, static_cast<unsigned>(zone.length));
    Serial.write(zone.data, zone.length < 60 ? zone.length : 60);
    Serial.println();
}

// What the zone holds, once the bridge had time to finish.
static ConfigZoneBackup readZone(const char* title) {
    delay(1000);
    static ConfigZoneBackup zone;
    zone.take(bridge);
    tracedWire.clear();
    printZone(title, zone);
    return zone;
}

static bool saveAndTrace(const char* title) {
    tracedWire.clear();
    const bool saved = config.save();
    tracedWire.print(title);
    Serial.printf("SAVE %s: %s, lastSaveError %d\n", title, saved ? "true" : "FALSE",
                  static_cast<int>(config.lastSaveError()));
    readZone(title);
    return saved;
}

void setUp(void) {
    config.clear();
}

void tearDown(void) {}

void test_steami_config_begin(void) {
    TEST_ASSERT_TRUE(config.begin());
}

void test_steami_config_board_info_round_trip(void) {
    config.setBoardRevision(3);
    config.setBoardName("STeaMi-HW");

    TEST_ASSERT_TRUE(saveAndTrace("board_info"));

    config.clear();
    TEST_ASSERT_TRUE(config.load());

    int32_t revision = 0;
    String name;

    TEST_ASSERT_TRUE(config.boardRevision(revision));
    TEST_ASSERT_EQUAL_INT32(3, revision);

    TEST_ASSERT_TRUE(config.boardName(name));
    TEST_ASSERT_EQUAL_STRING("STeaMi-HW", name.c_str());
}

void test_steami_config_temperature_calibration_round_trip(void) {
    TEST_ASSERT_TRUE(config.setTemperatureCalibration("hts221", 1.01f, -0.5f));
    TEST_ASSERT_TRUE(saveAndTrace("temperature"));

    config.clear();
    TEST_ASSERT_TRUE(config.load());

    TemperatureCalibration calibration;
    TEST_ASSERT_TRUE(config.getTemperatureCalibration("hts221", calibration));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.01f, calibration.gain);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -0.5f, calibration.offset);
}

void test_steami_config_boot_counter_round_trip(void) {
    config.setBootCount(41);
    TEST_ASSERT_TRUE(saveAndTrace("boot_counter 41"));

    config.clear();
    TEST_ASSERT_TRUE(config.load());

    uint32_t count = 0;
    TEST_ASSERT_TRUE(config.bootCount(count));
    TEST_ASSERT_EQUAL_UINT32(41, count);

    TEST_ASSERT_EQUAL_UINT32(42, config.incrementBootCount());
    TEST_ASSERT_TRUE(saveAndTrace("boot_counter 42"));

    config.clear();
    TEST_ASSERT_TRUE(config.load());
    TEST_ASSERT_TRUE(config.bootCount(count));
    TEST_ASSERT_EQUAL_UINT32(42, count);
}

void test_steami_config_mixed_small_config_round_trip(void) {
    config.setBoardRevision(4);
    config.setBoardName("STeaMi");
    TEST_ASSERT_TRUE(config.setTemperatureCalibration("hts221", 1.02f, -0.25f));
    config.setBootCount(9);

    TEST_ASSERT_TRUE(saveAndTrace("mixed_small"));

    config.clear();
    TEST_ASSERT_TRUE(config.load());

    int32_t revision = 0;
    String name;
    TemperatureCalibration calibration;
    uint32_t count = 0;

    TEST_ASSERT_TRUE(config.boardRevision(revision));
    TEST_ASSERT_EQUAL_INT32(4, revision);

    TEST_ASSERT_TRUE(config.boardName(name));
    TEST_ASSERT_EQUAL_STRING("STeaMi", name.c_str());

    TEST_ASSERT_TRUE(config.getTemperatureCalibration("hts221", calibration));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.02f, calibration.gain);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -0.25f, calibration.offset);

    TEST_ASSERT_TRUE(config.bootCount(count));
    TEST_ASSERT_EQUAL_UINT32(9, count);
}

void test_steami_config_long_config_round_trip(void) {
    // Longer than one 256-byte READ_CONFIG block.
    String name;
    for (int i = 0; i < 400; ++i) {
        name += static_cast<char>('a' + (i % 26));
    }
    config.setBoardName(name);
    config.setBootCount(1234);

    TEST_ASSERT_TRUE(saveAndTrace("long"));

    config.clear();
    TEST_ASSERT_TRUE(config.load());

    String loaded;
    uint32_t count = 0;
    TEST_ASSERT_TRUE(config.boardName(loaded));
    TEST_ASSERT_EQUAL_STRING(name.c_str(), loaded.c_str());
    TEST_ASSERT_TRUE(config.bootCount(count));
    TEST_ASSERT_EQUAL_UINT32(1234, count);
}

void test_steami_config_restore_board_config(void) {
    tracedWire.clear();
    const bool restored = backup.restore(bridge);
    tracedWire.print("restore");
    Serial.printf("RESTORE: %s\n", restored ? "true" : "FALSE");
    const ConfigZoneBackup zone = readZone("after restore");

    TEST_ASSERT_TRUE(restored);
    TEST_ASSERT_EQUAL_UINT32(backup.length, zone.length);
    TEST_ASSERT_EQUAL_INT(0, memcmp(backup.data, zone.data, backup.length));
}

void test_daplink_firmware_has_config_zone(void) {
    TEST_FAIL_MESSAGE("DAPLink firmware without config zone: update it to run this suite.");
}

void setup() {
    delay(2000);
    bridge.begin();

    UNITY_BEGIN();
    if (!bridge.hasConfigZone()) {
        // Never send config commands to such a firmware: it locks up.
        RUN_TEST(test_daplink_firmware_has_config_zone);
        UNITY_END();
        return;
    }
    backup.take(bridge);
    char release[24];
    bridge.firmwareReleaseName(release, sizeof(release));
    Serial.printf("DAPLINK %s\n", release);
    printZone("before the tests", backup);

    RUN_TEST(test_steami_config_begin);
    RUN_TEST(test_steami_config_board_info_round_trip);
    RUN_TEST(test_steami_config_temperature_calibration_round_trip);
    RUN_TEST(test_steami_config_boot_counter_round_trip);
    RUN_TEST(test_steami_config_mixed_small_config_round_trip);
    RUN_TEST(test_steami_config_long_config_round_trip);
    RUN_TEST(test_steami_config_restore_board_config);
    UNITY_END();
}

void loop() {}
