// SPDX-License-Identifier: GPL-3.0-or-later

#include <math.h>
#include <string.h>
#include <unity.h>

#include <cstdint>
#include <string>
#include <vector>

#include "FakeDaplinkBridge.h"
#include "SteamiConfig.h"
#include "SteamiDaplinkBridge.h"
#include "Wire.h"

SteamiDaplinkBridge bridge(Wire);
SteamiConfig config(bridge);

struct FakeTemperatureSensor {
    float refLow = 0.0f;
    float measLow = 0.0f;
    float refHigh = 0.0f;
    float measHigh = 0.0f;
    bool called = false;

    void calibrateTemperature(float newRefLow, float newMeasLow, float newRefHigh,
                              float newMeasHigh) {
        refLow = newRefLow;
        measLow = newMeasLow;
        refHigh = newRefHigh;
        measHigh = newMeasHigh;
        called = true;
    }
};

struct FakeAccelerometer {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    bool called = false;

    void setAccelOffset(float newX, float newY, float newZ) {
        x = newX;
        y = newY;
        z = newZ;
        called = true;
    }
};

struct FakeMicrophone {
    float offset = 0.0f;
    bool called = false;

    void setLevelOffset(float newOffset) {
        offset = newOffset;
        called = true;
    }
};

void setUp(void) {
    Wire = TwoWire();
    bridge = SteamiDaplinkBridge(Wire);
    config = SteamiConfig(bridge);
}

void tearDown(void) {}

void test_initial_config_is_empty(void) {
    int32_t revision = 0;
    String name;
    uint32_t bootCount = 0;
    TemperatureCalibration temperature;
    MagnetometerCalibration magnetometer;
    AccelerometerCalibration accelerometer;

    TEST_ASSERT_FALSE(config.boardRevision(revision));
    TEST_ASSERT_FALSE(config.boardName(name));
    TEST_ASSERT_FALSE(config.bootCount(bootCount));
    TEST_ASSERT_FALSE(config.getTemperatureCalibration("hts221", temperature));
    TEST_ASSERT_FALSE(config.getMagnetometerCalibration(magnetometer));
    TEST_ASSERT_FALSE(config.getAccelerometerCalibration(accelerometer));
}

void test_board_revision_set_get_and_clear(void) {
    int32_t revision = 0;

    config.setBoardRevision(3);
    TEST_ASSERT_TRUE(config.boardRevision(revision));
    TEST_ASSERT_EQUAL_INT32(3, revision);

    config.clearBoardRevision();
    TEST_ASSERT_FALSE(config.boardRevision(revision));
}

void test_board_name_set_get_and_clear(void) {
    String name;

    config.setBoardName("STeaMi-Test");
    TEST_ASSERT_TRUE(config.boardName(name));
    TEST_ASSERT_EQUAL_STRING("STeaMi-Test", name.c_str());

    config.clearBoardName();
    TEST_ASSERT_FALSE(config.boardName(name));
}

// The portable part has no String: a sketch may use its types too.
void test_board_name_as_c_string_and_std_string(void) {
    std::string name = "unchanged";
    TEST_ASSERT_FALSE(config.boardName(name));
    TEST_ASSERT_EQUAL_STRING("unchanged", name.c_str());

    config.setBoardName(String("STeaMi-01"));
    TEST_ASSERT_TRUE(config.boardName(name));
    TEST_ASSERT_EQUAL_STRING("STeaMi-01", name.c_str());

    config.setBoardName(static_cast<const char*>(nullptr));
    TEST_ASSERT_TRUE(config.boardName(name));
    TEST_ASSERT_EQUAL_STRING("", name.c_str());
}

void test_temperature_calibration_supported_sensors(void) {
    const char* sensors[] = {
        "hts221", "lis2mdl", "ism330dl", "wsen_hids", "wsen_pads", "bme280",
    };

    for (size_t i = 0; i < sizeof(sensors) / sizeof(sensors[0]); ++i) {
        const float gain = 1.0f + static_cast<float>(i) * 0.01f;
        const float offset = -0.5f + static_cast<float>(i) * 0.1f;

        TEST_ASSERT_TRUE(config.setTemperatureCalibration(sensors[i], gain, offset));

        TemperatureCalibration calibration;
        TEST_ASSERT_TRUE(config.getTemperatureCalibration(sensors[i], calibration));
        TEST_ASSERT_FLOAT_WITHIN(0.0001f, gain, calibration.gain);
        TEST_ASSERT_FLOAT_WITHIN(0.0001f, offset, calibration.offset);
    }
}

void test_temperature_calibration_rejects_unknown_sensor(void) {
    TemperatureCalibration calibration;

    TEST_ASSERT_FALSE(config.setTemperatureCalibration("unknown", 1.0f, 0.0f));
    TEST_ASSERT_FALSE(config.getTemperatureCalibration("unknown", calibration));
    TEST_ASSERT_FALSE(config.clearTemperatureCalibration("unknown"));
}

void test_temperature_calibration_clear(void) {
    TemperatureCalibration calibration;

    TEST_ASSERT_TRUE(config.setTemperatureCalibration("hts221", 1.02f, -0.3f));
    TEST_ASSERT_TRUE(config.clearTemperatureCalibration("hts221"));
    TEST_ASSERT_FALSE(config.getTemperatureCalibration("hts221", calibration));
}

void test_apply_temperature_calibration_uses_linear_hook(void) {
    FakeTemperatureSensor sensor;

    TEST_ASSERT_TRUE(config.setTemperatureCalibration("hts221", 1.25f, -0.5f));
    TEST_ASSERT_TRUE(config.applyTemperatureCalibration("hts221", sensor));

    TEST_ASSERT_TRUE(sensor.called);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, -0.5f, sensor.refLow);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, sensor.measLow);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.75f, sensor.refHigh);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, sensor.measHigh);
}

void test_apply_temperature_calibration_returns_false_when_missing(void) {
    FakeTemperatureSensor sensor;

    TEST_ASSERT_FALSE(config.applyTemperatureCalibration("hts221", sensor));
    TEST_ASSERT_FALSE(sensor.called);
}

void test_magnetometer_calibration_set_get_and_clear(void) {
    config.setMagnetometerCalibration(12.3f, -5.1f, 0.8f, 1.01f, 0.98f, 1.0f);

    MagnetometerCalibration calibration;
    TEST_ASSERT_TRUE(config.getMagnetometerCalibration(calibration));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 12.3f, calibration.hardIronX);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, -5.1f, calibration.hardIronY);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.8f, calibration.hardIronZ);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.01f, calibration.softIronX);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.98f, calibration.softIronY);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, calibration.softIronZ);

    config.clearMagnetometerCalibration();
    TEST_ASSERT_FALSE(config.getMagnetometerCalibration(calibration));
}

void test_accelerometer_calibration_set_get_and_clear(void) {
    config.setAccelerometerCalibration(0.01f, -0.02f, 0.03f);

    AccelerometerCalibration calibration;
    TEST_ASSERT_TRUE(config.getAccelerometerCalibration(calibration));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.01f, calibration.offsetX);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, -0.02f, calibration.offsetY);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.03f, calibration.offsetZ);

    config.clearAccelerometerCalibration();
    TEST_ASSERT_FALSE(config.getAccelerometerCalibration(calibration));
}

void test_apply_accelerometer_calibration_uses_driver_hook(void) {
    FakeAccelerometer sensor;

    config.setAccelerometerCalibration(0.01f, -0.02f, 0.03f);
    TEST_ASSERT_TRUE(config.applyAccelerometerCalibration(sensor));

    TEST_ASSERT_TRUE(sensor.called);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.01f, sensor.x);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, -0.02f, sensor.y);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.03f, sensor.z);
}

void test_apply_accelerometer_calibration_returns_false_when_missing(void) {
    FakeAccelerometer sensor;

    TEST_ASSERT_FALSE(config.applyAccelerometerCalibration(sensor));
    TEST_ASSERT_FALSE(sensor.called);
}

void test_boot_counter_set_get_and_increment(void) {
    uint32_t count = 0;

    TEST_ASSERT_FALSE(config.bootCount(count));

    TEST_ASSERT_EQUAL_UINT32(1, config.incrementBootCount());
    TEST_ASSERT_TRUE(config.bootCount(count));
    TEST_ASSERT_EQUAL_UINT32(1, count);

    config.setBootCount(41);
    TEST_ASSERT_TRUE(config.bootCount(count));
    TEST_ASSERT_EQUAL_UINT32(41, count);

    TEST_ASSERT_EQUAL_UINT32(42, config.incrementBootCount());
    TEST_ASSERT_TRUE(config.bootCount(count));
    TEST_ASSERT_EQUAL_UINT32(42, count);
}

void test_clear_resets_all_in_memory_values(void) {
    config.setBoardRevision(3);
    config.setBoardName("STeaMi");
    config.setTemperatureCalibration("hts221", 1.01f, -0.5f);
    config.setMagnetometerCalibration(1.0f, 2.0f, 3.0f, 1.1f, 1.2f, 1.3f);
    config.setAccelerometerCalibration(0.1f, 0.2f, 0.3f);
    config.setBootCount(7);

    config.clear();

    int32_t revision = 0;
    String name;
    uint32_t bootCount = 0;
    TemperatureCalibration temperature;
    MagnetometerCalibration magnetometer;
    AccelerometerCalibration accelerometer;

    TEST_ASSERT_FALSE(config.boardRevision(revision));
    TEST_ASSERT_FALSE(config.boardName(name));
    TEST_ASSERT_FALSE(config.bootCount(bootCount));
    TEST_ASSERT_FALSE(config.getTemperatureCalibration("hts221", temperature));
    TEST_ASSERT_FALSE(config.getMagnetometerCalibration(magnetometer));
    TEST_ASSERT_FALSE(config.getAccelerometerCalibration(accelerometer));
}

// ---------------------------------------------------------------------
// Persistence, against a model of the bridge firmware
// ---------------------------------------------------------------------

static FakeDaplinkBridge& attachFirmware() {
    static FakeDaplinkBridge firmware;
    firmware = FakeDaplinkBridge();
    Wire.attachDevice(DAPLINK_BRIDGE_DEFAULT_ADDR, &firmware);
    return firmware;
}

static String repeat(char c, size_t count) {
    String text;
    for (size_t i = 0; i < count; ++i) {
        text += c;
    }
    return text;
}

void test_save_then_load_round_trip(void) {
    attachFirmware();
    TEST_ASSERT_TRUE(config.begin());

    config.setBoardRevision(3);
    config.setBoardName("STeaMi \"C1\"");
    config.setTemperatureCalibration("wsen_hids", 1.02f, -0.75f);
    config.setMagnetometerCalibration(10.5f, -3.25f, 0.0f, 1.1f, 0.9f, 1.0f);
    config.setAccelerometerCalibration(0.01f, -0.02f, 0.03f);
    config.setBootCount(12);
    TEST_ASSERT_TRUE(config.save());

    SteamiConfig reloaded(bridge);
    TEST_ASSERT_TRUE(reloaded.load());

    int32_t revision = 0;
    String name;
    uint32_t bootCount = 0;
    TemperatureCalibration temperature;
    MagnetometerCalibration magnetometer;
    AccelerometerCalibration accelerometer;

    TEST_ASSERT_TRUE(reloaded.boardRevision(revision));
    TEST_ASSERT_EQUAL_INT32(3, revision);
    TEST_ASSERT_TRUE(reloaded.boardName(name));
    TEST_ASSERT_EQUAL_STRING("STeaMi \"C1\"", name.c_str());
    TEST_ASSERT_TRUE(reloaded.getTemperatureCalibration("wsen_hids", temperature));
    TEST_ASSERT_EQUAL_FLOAT(1.02f, temperature.gain);
    TEST_ASSERT_EQUAL_FLOAT(-0.75f, temperature.offset);
    TEST_ASSERT_FALSE(reloaded.getTemperatureCalibration("hts221", temperature));
    TEST_ASSERT_TRUE(reloaded.getMagnetometerCalibration(magnetometer));
    TEST_ASSERT_EQUAL_FLOAT(-3.25f, magnetometer.hardIronY);
    TEST_ASSERT_EQUAL_FLOAT(0.9f, magnetometer.softIronY);
    TEST_ASSERT_TRUE(reloaded.getAccelerometerCalibration(accelerometer));
    TEST_ASSERT_EQUAL_FLOAT(-0.02f, accelerometer.offsetY);
    TEST_ASSERT_TRUE(reloaded.bootCount(bootCount));
    TEST_ASSERT_EQUAL_UINT32(12, bootCount);
}

void test_bme280_calibration_uses_short_key_bme(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    TEST_ASSERT_TRUE(config.begin());

    TEST_ASSERT_TRUE(config.setTemperatureCalibration("bme280", 1.0f, -2.0f));
    TEST_ASSERT_TRUE(config.save());

    const char* expected = "{\"tc\":{\"bme\":{\"g\":1,\"o\":-2}}}";
    TEST_ASSERT_EQUAL_STRING_LEN(expected, reinterpret_cast<const char*>(firmware.zone.data()),
                                 strlen(expected));
}

void test_load_reads_micropython_json(void) {
    // Same document as micropython-steami-lib's SteamiConfig.save(), so a
    // board calibrated from MicroPython keeps its settings under Arduino.
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.store(
        "{\"rev\":3,\"name\":\"STeaMi-01\",\"tc\":{\"hts\":{\"g\":1.0,\"o\":-0.5}},"
        "\"cm\":{\"hx\":12.5,\"hy\":-4.0,\"hz\":0.5,\"sx\":1.0,\"sy\":1.0,\"sz\":1.0},"
        "\"ca\":{\"ox\":0.01,\"oy\":0.0,\"oz\":-0.02},\"bc\":42}");

    TEST_ASSERT_TRUE(config.load());

    int32_t revision = 0;
    String name;
    uint32_t bootCount = 0;
    TemperatureCalibration temperature;
    MagnetometerCalibration magnetometer;

    TEST_ASSERT_TRUE(config.boardRevision(revision));
    TEST_ASSERT_EQUAL_INT32(3, revision);
    TEST_ASSERT_TRUE(config.boardName(name));
    TEST_ASSERT_EQUAL_STRING("STeaMi-01", name.c_str());
    TEST_ASSERT_TRUE(config.getTemperatureCalibration("hts221", temperature));
    TEST_ASSERT_EQUAL_FLOAT(-0.5f, temperature.offset);
    TEST_ASSERT_TRUE(config.getMagnetometerCalibration(magnetometer));
    TEST_ASSERT_EQUAL_FLOAT(12.5f, magnetometer.hardIronX);
    TEST_ASSERT_TRUE(config.bootCount(bootCount));
    TEST_ASSERT_EQUAL_UINT32(42, bootCount);
}

void test_save_and_load_config_longer_than_256_bytes(void) {
    attachFirmware();
    const String longName = repeat('n', 600);

    config.setBoardName(longName);
    config.setBootCount(7);
    TEST_ASSERT_TRUE(config.save());

    SteamiConfig reloaded(bridge);
    TEST_ASSERT_TRUE(reloaded.load());

    String name;
    uint32_t bootCount = 0;
    TEST_ASSERT_TRUE(reloaded.boardName(name));
    TEST_ASSERT_TRUE(name == longName);
    TEST_ASSERT_TRUE(reloaded.bootCount(bootCount));
    TEST_ASSERT_EQUAL_UINT32(7, bootCount);
}

void test_save_rejects_config_larger_than_zone(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.store("{\"bc\":1}");

    config.setBoardName(repeat('n', STEAMI_CONFIG_MAX_SIZE));
    TEST_ASSERT_FALSE(config.save());
    TEST_ASSERT_TRUE(config.lastSaveError() == SteamiConfig::SaveError::TOO_LARGE);

    // The previous content is left untouched.
    TEST_ASSERT_EQUAL_STRING_LEN("{\"bc\":1}", reinterpret_cast<const char*>(firmware.zone.data()),
                                 8);
}

// Values that no calibration has, and that the text of the zone cannot hold.
static const float kNotStorable[] = {NAN, INFINITY, -INFINITY, 2147483648.0f, -2147483648.0f};

// save() must refuse the settings, and leave the zone as it was.
static void checkInvalidValueIsRefused(FakeDaplinkBridge& firmware) {
    TEST_ASSERT_FALSE(config.save());
    TEST_ASSERT_TRUE(config.lastSaveError() == SteamiConfig::SaveError::INVALID_VALUE);
    TEST_ASSERT_EQUAL_STRING_LEN("{\"bc\":1}", reinterpret_cast<const char*>(firmware.zone.data()),
                                 8);
    config.clear();
}

void test_save_refuses_the_values_that_are_not_storable(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.store("{\"bc\":1}");

    for (const float bad : kNotStorable) {
        // Every float of the zone.
        TEST_ASSERT_TRUE(config.setTemperatureCalibration("bme280", bad, 0.0f));
        checkInvalidValueIsRefused(firmware);
        TEST_ASSERT_TRUE(config.setTemperatureCalibration("hts221", 1.0f, bad));
        checkInvalidValueIsRefused(firmware);
        for (int i = 0; i < 6; ++i) {
            float v[6] = {0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f};
            v[i] = bad;
            config.setMagnetometerCalibration(v[0], v[1], v[2], v[3], v[4], v[5]);
            checkInvalidValueIsRefused(firmware);
        }
        for (int i = 0; i < 3; ++i) {
            float v[3] = {0.0f, 0.0f, 0.0f};
            v[i] = bad;
            config.setAccelerometerCalibration(v[0], v[1], v[2]);
            checkInvalidValueIsRefused(firmware);
        }
        config.setMicrophoneCalibration(bad);
        checkInvalidValueIsRefused(firmware);
    }
}

void test_save_succeeds_once_the_invalid_value_is_cleared(void) {
    attachFirmware();
    config.setBootCount(2);
    config.setMagnetometerCalibration(INFINITY);
    TEST_ASSERT_FALSE(config.save());
    config.clearMagnetometerCalibration();
    TEST_ASSERT_TRUE(config.save());
    TEST_ASSERT_TRUE(config.lastSaveError() == SteamiConfig::SaveError::NONE);
}

void test_load_rejects_truncated_json(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.store("{\"rev\":3,\"bc\":4");

    TEST_ASSERT_FALSE(config.load());

    int32_t revision = 0;
    TEST_ASSERT_FALSE(config.boardRevision(revision));
}

void test_is_empty_tracks_every_field(void) {
    TEST_ASSERT_TRUE(config.isEmpty());

    config.setBoardRevision(3);
    TEST_ASSERT_FALSE(config.isEmpty());
    config.clear();

    config.setBoardName("STeaMi");
    TEST_ASSERT_FALSE(config.isEmpty());
    config.clear();

    config.setTemperatureCalibration("ism330dl", 1.0f, 0.5f);
    TEST_ASSERT_FALSE(config.isEmpty());
    config.clearTemperatureCalibration("ism330dl");
    TEST_ASSERT_TRUE(config.isEmpty());

    config.setMagnetometerCalibration(1.0f, 2.0f, 3.0f, 1.0f, 1.0f, 1.0f);
    TEST_ASSERT_FALSE(config.isEmpty());
    config.clear();

    config.setAccelerometerCalibration(0.1f, 0.2f, 0.3f);
    TEST_ASSERT_FALSE(config.isEmpty());
    config.clear();

    config.setBootCount(1);
    TEST_ASSERT_FALSE(config.isEmpty());
    config.clear();
    TEST_ASSERT_TRUE(config.isEmpty());
}

void test_load_of_empty_zone_gives_empty_config(void) {
    attachFirmware();
    config.setBootCount(5);

    TEST_ASSERT_TRUE(config.load());

    uint32_t bootCount = 0;
    TEST_ASSERT_FALSE(config.bootCount(bootCount));
    TEST_ASSERT_TRUE(config.isEmpty());
}

void test_load_of_stored_zone_is_not_empty(void) {
    attachFirmware();
    TEST_ASSERT_TRUE(config.begin());
    config.setTemperatureCalibration("lis2mdl", 1.0f, -1.5f);
    TEST_ASSERT_TRUE(config.save());

    SteamiConfig reloaded(bridge);
    TEST_ASSERT_TRUE(reloaded.load());
    TEST_ASSERT_FALSE(reloaded.isEmpty());
}

void test_legacy_firmware_is_refused_without_locking_it_up(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.legacyFirmware = true;

    TEST_ASSERT_FALSE(config.begin());
    TEST_ASSERT_FALSE(config.load());

    config.setBootCount(1);
    TEST_ASSERT_FALSE(config.save());

    TEST_ASSERT_EQUAL_INT(0, firmware.configCommandsOnLegacy);
    TEST_ASSERT_FALSE(firmware.hung);
}

// ---------------------------------------------------------------------
// Why save() failed: lastSaveError()
// ---------------------------------------------------------------------

static bool zoneIsErased(const FakeDaplinkBridge& firmware) {
    for (uint8_t byte : firmware.zone) {
        if (byte != 0xFF) {
            return false;
        }
    }
    return true;
}

void test_last_save_error_is_none_before_any_save(void) {
    TEST_ASSERT_TRUE(config.lastSaveError() == SteamiConfig::SaveError::NONE);
}

void test_last_save_error_is_none_after_a_successful_save(void) {
    attachFirmware();
    config.setBootCount(3);

    TEST_ASSERT_TRUE(config.save());
    TEST_ASSERT_TRUE(config.lastSaveError() == SteamiConfig::SaveError::NONE);
}

void test_save_without_config_zone_reports_it(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.legacyFirmware = true;

    config.setBootCount(1);
    TEST_ASSERT_FALSE(config.save());

    TEST_ASSERT_TRUE(config.lastSaveError() == SteamiConfig::SaveError::NO_CONFIG_ZONE);
    TEST_ASSERT_EQUAL_INT(0, firmware.configCommandsOnLegacy);
}

void test_save_reports_a_failed_erase(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    TEST_ASSERT_TRUE(config.begin());
    firmware.store("{\"bc\":1}");
    firmware.failWrites = true;

    config.setBootCount(2);
    TEST_ASSERT_FALSE(config.save());

    TEST_ASSERT_TRUE(config.lastSaveError() == SteamiConfig::SaveError::ERASE_FAILED);
}

void test_save_reports_a_write_that_failed_after_the_erase(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    TEST_ASSERT_TRUE(config.begin());
    firmware.store("{\"rev\":131,\"bc\":1}");
    firmware.failConfigWrites = true;

    config.setBoardRevision(131);
    config.setBootCount(2);
    TEST_ASSERT_FALSE(config.save());

    // The zone is lost, the settings are still in memory.
    TEST_ASSERT_TRUE(config.lastSaveError() == SteamiConfig::SaveError::WRITE_FAILED);
    TEST_ASSERT_TRUE(zoneIsErased(firmware));
    int32_t revision = 0;
    TEST_ASSERT_TRUE(config.boardRevision(revision));
    TEST_ASSERT_EQUAL_INT32(131, revision);
}

void test_save_again_after_a_failed_write_restores_the_zone(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    TEST_ASSERT_TRUE(config.begin());
    firmware.failConfigWrites = true;

    config.setBoardRevision(131);
    TEST_ASSERT_FALSE(config.save());

    firmware.failConfigWrites = false;
    TEST_ASSERT_TRUE(config.save());
    TEST_ASSERT_TRUE(config.lastSaveError() == SteamiConfig::SaveError::NONE);

    SteamiConfig reloaded(bridge);
    TEST_ASSERT_TRUE(reloaded.load());
    int32_t revision = 0;
    TEST_ASSERT_TRUE(reloaded.boardRevision(revision));
    TEST_ASSERT_EQUAL_INT32(131, revision);
}

void test_save_error_text_names_every_error(void) {
    const SteamiConfig::SaveError errors[] = {
        SteamiConfig::SaveError::NONE,         SteamiConfig::SaveError::NO_CONFIG_ZONE,
        SteamiConfig::SaveError::TOO_LARGE,    SteamiConfig::SaveError::ERASE_FAILED,
        SteamiConfig::SaveError::WRITE_FAILED, SteamiConfig::SaveError::INVALID_VALUE,
    };
    const size_t count = sizeof(errors) / sizeof(errors[0]);
    for (size_t i = 0; i < count; ++i) {
        const char* text = SteamiConfig::saveErrorText(errors[i]);
        TEST_ASSERT_NOT_NULL(text);
        TEST_ASSERT_TRUE(strlen(text) > 0);
        for (size_t j = 0; j < i; ++j) {
            TEST_ASSERT_TRUE(strcmp(text, SteamiConfig::saveErrorText(errors[j])) != 0);
        }
    }
}

void test_save_error_zone_may_be_lost_only_after_the_erase_started(void) {
    TEST_ASSERT_FALSE(SteamiConfig::saveErrorMayHaveEmptiedZone(SteamiConfig::SaveError::NONE));
    TEST_ASSERT_FALSE(
        SteamiConfig::saveErrorMayHaveEmptiedZone(SteamiConfig::SaveError::NO_CONFIG_ZONE));
    TEST_ASSERT_FALSE(
        SteamiConfig::saveErrorMayHaveEmptiedZone(SteamiConfig::SaveError::TOO_LARGE));
    TEST_ASSERT_FALSE(
        SteamiConfig::saveErrorMayHaveEmptiedZone(SteamiConfig::SaveError::INVALID_VALUE));
    TEST_ASSERT_TRUE(
        SteamiConfig::saveErrorMayHaveEmptiedZone(SteamiConfig::SaveError::ERASE_FAILED));
    TEST_ASSERT_TRUE(
        SteamiConfig::saveErrorMayHaveEmptiedZone(SteamiConfig::SaveError::WRITE_FAILED));
}

// ---------------------------------------------------------------------
// Microphone calibration ("mi")
// ---------------------------------------------------------------------

void test_microphone_calibration_round_trip(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    TEST_ASSERT_TRUE(config.begin());

    config.setMicrophoneCalibration(3.0f);
    TEST_ASSERT_FALSE(config.isEmpty());
    TEST_ASSERT_TRUE(config.save());

    // Same float format as the other entries.
    const char* expected = "{\"mi\":{\"o\":3}}";
    TEST_ASSERT_EQUAL_STRING_LEN(expected, reinterpret_cast<const char*>(firmware.zone.data()),
                                 strlen(expected));

    SteamiConfig reloaded(bridge);
    TEST_ASSERT_TRUE(reloaded.load());
    MicrophoneCalibration microphone;
    TEST_ASSERT_TRUE(reloaded.getMicrophoneCalibration(microphone));
    TEST_ASSERT_EQUAL_FLOAT(3.0f, microphone.offset);
}

void test_microphone_calibration_reads_micropython_json(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.store("{\"mi\": {\"o\": -1.25}}");

    TEST_ASSERT_TRUE(config.load());
    MicrophoneCalibration microphone;
    TEST_ASSERT_TRUE(config.getMicrophoneCalibration(microphone));
    TEST_ASSERT_EQUAL_FLOAT(-1.25f, microphone.offset);
}

void test_microphone_calibration_clear(void) {
    MicrophoneCalibration microphone;
    TEST_ASSERT_FALSE(config.getMicrophoneCalibration(microphone));

    config.setMicrophoneCalibration(-4.5f);
    TEST_ASSERT_TRUE(config.getMicrophoneCalibration(microphone));
    TEST_ASSERT_EQUAL_FLOAT(-4.5f, microphone.offset);

    config.clearMicrophoneCalibration();
    TEST_ASSERT_FALSE(config.getMicrophoneCalibration(microphone));
    TEST_ASSERT_TRUE(config.isEmpty());

    config.setMicrophoneCalibration(1.0f);
    config.clear();
    TEST_ASSERT_FALSE(config.getMicrophoneCalibration(microphone));
    TEST_ASSERT_TRUE(config.isEmpty());
}

void test_microphone_entry_malformed(void) {
    // A malformed "mi" entry is ignored: no calibration, and the rest of the config still loads.
    const char* const documents[] = {
        "{\"rev\":131,\"mi\":{\"o\":\"x\"}}",
        "{\"rev\":131,\"mi\":{}}",
        "{\"rev\":131,\"mi\":3}",
    };
    for (const char* document : documents) {
        FakeDaplinkBridge& firmware = attachFirmware();
        firmware.store(document);
        TEST_ASSERT_TRUE_MESSAGE(config.load(), document);

        MicrophoneCalibration microphone;
        TEST_ASSERT_FALSE_MESSAGE(config.getMicrophoneCalibration(microphone), document);
        TEST_ASSERT_EQUAL_FLOAT(0.0f, microphone.offset);
        int32_t revision = 0;
        TEST_ASSERT_TRUE_MESSAGE(config.boardRevision(revision), document);
        TEST_ASSERT_EQUAL_INT32(131, revision);

        FakeMicrophone mic;
        TEST_ASSERT_FALSE(config.applyMicrophoneCalibration(mic));
        TEST_ASSERT_FALSE(mic.called);
    }
}

void test_apply_microphone_calibration_uses_level_offset(void) {
    FakeMicrophone mic;
    TEST_ASSERT_FALSE(config.applyMicrophoneCalibration(mic));
    TEST_ASSERT_FALSE(mic.called);

    config.setMicrophoneCalibration(2.5f);
    TEST_ASSERT_TRUE(config.applyMicrophoneCalibration(mic));
    TEST_ASSERT_TRUE(mic.called);
    TEST_ASSERT_EQUAL_FLOAT(2.5f, mic.offset);
}

void test_other_entries_survive_microphone(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.store(
        "{\"rev\":131,\"tc\":{\"bme\":{\"g\":1.0,\"o\":-2.0}},"
        "\"cm\":{\"hx\":12.5,\"hy\":-4.0,\"hz\":0.5,\"sx\":1.0,\"sy\":1.0,\"sz\":1.0},"
        "\"ca\":{\"ox\":0.01,\"oy\":0.0,\"oz\":-0.02}}");
    TEST_ASSERT_TRUE(config.load());

    config.setMicrophoneCalibration(6.0f);
    TEST_ASSERT_TRUE(config.save());
    config.clearMicrophoneCalibration();
    TEST_ASSERT_TRUE(config.save());

    SteamiConfig reloaded(bridge);
    TEST_ASSERT_TRUE(reloaded.load());
    MicrophoneCalibration microphone;
    TemperatureCalibration temperature;
    MagnetometerCalibration magnetometer;
    AccelerometerCalibration accelerometer;
    TEST_ASSERT_FALSE(reloaded.getMicrophoneCalibration(microphone));
    TEST_ASSERT_TRUE(reloaded.getTemperatureCalibration("bme280", temperature));
    TEST_ASSERT_EQUAL_FLOAT(-2.0f, temperature.offset);
    TEST_ASSERT_TRUE(reloaded.getMagnetometerCalibration(magnetometer));
    TEST_ASSERT_EQUAL_FLOAT(12.5f, magnetometer.hardIronX);
    TEST_ASSERT_TRUE(reloaded.getAccelerometerCalibration(accelerometer));
    TEST_ASSERT_EQUAL_FLOAT(-0.02f, accelerometer.offsetZ);
    int32_t revision = 0;
    TEST_ASSERT_TRUE(reloaded.boardRevision(revision));
    TEST_ASSERT_EQUAL_INT32(131, revision);
}

// Turning the board in every direction spans about 2 x 300 LSB per axis for the Earth field
// (1.5 mG/LSB); an unturned board only spans the noise, a few LSB.
void test_unturned_magnetometer_axis_accepts_a_turned_board(void) {
    TEST_ASSERT_EQUAL_FLOAT(200.0f, SteamiConfig::MIN_MAGNETOMETER_RANGE_LSB);
    TEST_ASSERT_EQUAL_CHAR('\0', SteamiConfig::unturnedMagnetometerAxis(310.0f, 295.0f, 320.0f));
    // A range of exactly the minimum (scale 100 LSB) is accepted.
    TEST_ASSERT_EQUAL_CHAR('\0', SteamiConfig::unturnedMagnetometerAxis(100.0f, 100.0f, 100.0f));
}

void test_unturned_magnetometer_axis_names_the_first_short_axis(void) {
    // Board left on the table: every scale is the noise range.
    TEST_ASSERT_EQUAL_CHAR('X', SteamiConfig::unturnedMagnetometerAxis(3.0f, 2.5f, 4.0f));
    // Turned flat only: X and Y are covered, Z stays close to the vertical field.
    TEST_ASSERT_EQUAL_CHAR('Z', SteamiConfig::unturnedMagnetometerAxis(300.0f, 300.0f, 20.0f));
    TEST_ASSERT_EQUAL_CHAR('Y', SteamiConfig::unturnedMagnetometerAxis(300.0f, 99.9f, 20.0f));
}

void test_unturned_magnetometer_axis_refuses_the_neutral_and_invalid_scales(void) {
    // calibrateMinmax3d() stores 1 for an axis that did not move at all.
    TEST_ASSERT_EQUAL_CHAR('X', SteamiConfig::unturnedMagnetometerAxis(1.0f, 1.0f, 1.0f));
    TEST_ASSERT_EQUAL_CHAR('Y', SteamiConfig::unturnedMagnetometerAxis(300.0f, -300.0f, 300.0f));
    TEST_ASSERT_EQUAL_CHAR('Z', SteamiConfig::unturnedMagnetometerAxis(300.0f, 300.0f, NAN));
}

// ---------------------------------------------------------------------
// JSON text: a board keeps the zone of an older version of the library, and MicroPython reads the
// same zone. The bytes must not change.
// ---------------------------------------------------------------------

// What save() writes in an empty zone.
static std::string savedText() {
    FakeDaplinkBridge& firmware = attachFirmware();
    TEST_ASSERT_TRUE(config.save());
    std::string text;
    for (uint8_t byte : firmware.zone) {
        if (byte == 0xFF) {
            break;
        }
        text += static_cast<char>(byte);
    }
    return text;
}

static std::string savedFloat(float value) {
    config.clear();
    config.setMicrophoneCalibration(value);
    const std::string text = savedText();
    const std::string head = "{\"mi\":{\"o\":";
    TEST_ASSERT_EQUAL_STRING(head.c_str(), text.substr(0, head.size()).c_str());
    TEST_ASSERT_EQUAL_STRING("}}", text.substr(text.size() - 2).c_str());
    return text.substr(head.size(), text.size() - head.size() - 2);
}

// The text of a float: String(value, 6) of the STM32 Arduino core, without its last zeros.
static std::string referenceFloat(float value) {
    std::string text = String(value, 6).c_str();
    while (text.back() == '0') {
        text.pop_back();
    }
    if (text.back() == '.') {
        text.pop_back();
    }
    return text;
}

void test_json_text_of_every_field(void) {
    config.setBoardRevision(-131);
    config.setBoardName("a\"b\\c\b\f\n\r\t\x01/\xC3\xA9");
    const char* sensors[] = {"hts221", "lis2mdl", "ism330dl", "wsen_hids", "wsen_pads", "bme280"};
    for (const char* sensor : sensors) {
        TEST_ASSERT_TRUE(config.setTemperatureCalibration(sensor, 1.02f, -0.75f));
    }
    config.setMagnetometerCalibration(10.5f, -3.25f, 0.0f, 1.1f, 0.9f, 1.0f);
    config.setAccelerometerCalibration(0.01f, -0.02f, 0.03f);
    config.setMicrophoneCalibration(-3.5f);
    config.setBootCount(UINT32_MAX);

    TEST_ASSERT_EQUAL_STRING(
        "{\"rev\":-131,\"name\":\"a\\\"b\\\\c\\b\\f\\n\\r\\t/\xC3\xA9\",\"tc\":{"
        "\"hts\":{\"g\":1.02,\"o\":-0.75},\"mag\":{\"g\":1.02,\"o\":-0.75},"
        "\"ism\":{\"g\":1.02,\"o\":-0.75},\"hid\":{\"g\":1.02,\"o\":-0.75},"
        "\"pad\":{\"g\":1.02,\"o\":-0.75},\"bme\":{\"g\":1.02,\"o\":-0.75}},"
        "\"cm\":{\"hx\":10.5,\"hy\":-3.25,\"hz\":0,\"sx\":1.1,\"sy\":0.9,\"sz\":1},"
        "\"ca\":{\"ox\":0.01,\"oy\":-0.02,\"oz\":0.03},\"mi\":{\"o\":-3.5},\"bc\":4294967295}",
        savedText().c_str());
}

void test_json_text_of_an_empty_config(void) {
    TEST_ASSERT_EQUAL_STRING("{}", savedText().c_str());
}

void test_json_text_of_the_integer_limits(void) {
    config.setBoardRevision(INT32_MIN);
    config.setBootCount(0);
    TEST_ASSERT_EQUAL_STRING("{\"rev\":-2147483648,\"bc\":0}", savedText().c_str());
}

void test_json_text_of_the_floats(void) {
    const struct {
        float value;
        const char* text;
    } cases[] = {
        {0.0f, "0"},
        {-0.0f, "0"},
        {1.0f, "1"},
        {-1.0f, "-1"},
        {10.0f, "10"},
        {100.0f, "100"},
        {0.1f, "0.1"},
        {-0.05f, "-0.05"},
        {1.000001f, "1.000001"},
        {0.000001f, "0.000001"},
        {0.0000004f, "0"},
        {-0.0000004f, "-0"},
        {0.0000006f, "0.000001"},
        {0.9999999f, "1"},
        {1.9999999f, "2"},
        {0.0078125f, "0.007813"},    // a tie: rounded up
        {-0.0234375f, "-0.023438"},  // away from 0
        {123.456f, "123.456001"},
        {16777216.0f, "16777216"},
        {-2147483520.0f, "-2147483520"},
        {1e-30f, "0"},
        {2147483520.0f, "2147483520"},  // the largest that save() accepts
    };
    for (const auto& c : cases) {
        TEST_ASSERT_EQUAL_STRING(c.text, savedFloat(c.value).c_str());
        TEST_ASSERT_EQUAL_STRING(c.text, referenceFloat(c.value).c_str());
    }
}

// Save the values by groups of 22, the floats of a full configuration, and compare the whole text.
static void checkFloats(const std::vector<float>& values) {
    static const char* const kSensors[] = {"hts221",    "lis2mdl",   "ism330dl",
                                           "wsen_hids", "wsen_pads", "bme280"};
    static const char* const kKeys[] = {"hts", "mag", "ism", "hid", "pad", "bme"};
    for (size_t start = 0; start + 22 <= values.size(); start += 22) {
        const float* v = &values[start];
        std::string t[22];
        for (size_t i = 0; i < 22; ++i) {
            t[i] = referenceFloat(v[i]);
        }

        config.clear();
        std::string expected = "{\"tc\":{";
        for (size_t i = 0; i < 6; ++i) {
            config.setTemperatureCalibration(kSensors[i], v[2 * i], v[2 * i + 1]);
            expected += std::string(i == 0 ? "" : ",") + "\"" + kKeys[i] + "\":{\"g\":" + t[2 * i] +
                        ",\"o\":" + t[2 * i + 1] + "}";
        }
        config.setMagnetometerCalibration(v[12], v[13], v[14], v[15], v[16], v[17]);
        expected += "},\"cm\":{\"hx\":" + t[12] + ",\"hy\":" + t[13] + ",\"hz\":" + t[14] +
                    ",\"sx\":" + t[15] + ",\"sy\":" + t[16] + ",\"sz\":" + t[17] + "}";
        config.setAccelerometerCalibration(v[18], v[19], v[20]);
        expected += ",\"ca\":{\"ox\":" + t[18] + ",\"oy\":" + t[19] + ",\"oz\":" + t[20] + "}";
        config.setMicrophoneCalibration(v[21]);
        expected += ",\"mi\":{\"o\":" + t[21] + "}}";

        TEST_ASSERT_EQUAL_STRING(expected.c_str(), savedText().c_str());
    }
}

void test_json_text_of_many_floats(void) {
    std::vector<float> values;
    uint32_t state = 1;
    auto next = [&state]() {  // xorshift32: the same values at every run
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    };

    for (int i = 0; i < 11000; ++i) {
        // Any bit pattern that save() accepts: tiny, huge, subnormal.
        const uint32_t bits = next();
        float any = 0.0f;
        memcpy(&any, &bits, sizeof(any));
        values.push_back(fabsf(any) < 2147483648.0f ? any : 0.0f);
        // The range of the calibrations.
        values.push_back((static_cast<float>(next() % 2000001) - 1000000.0f) / 1000.0f);
        values.push_back((static_cast<float>(next() % 2000001) - 1000000.0f) / 1000000.0f);
        // The ties of the sixth decimal, and their neighbours.
        const float tie = static_cast<float>(next() % 4096) / 128.0f;
        values.push_back(tie);
        values.push_back(nextafterf(tie, 0.0f));
        values.push_back(-nextafterf(tie, 100.0f));
    }
    checkFloats(values);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_initial_config_is_empty);
    RUN_TEST(test_board_revision_set_get_and_clear);
    RUN_TEST(test_board_name_set_get_and_clear);
    RUN_TEST(test_board_name_as_c_string_and_std_string);
    RUN_TEST(test_temperature_calibration_supported_sensors);
    RUN_TEST(test_temperature_calibration_rejects_unknown_sensor);
    RUN_TEST(test_temperature_calibration_clear);
    RUN_TEST(test_apply_temperature_calibration_uses_linear_hook);
    RUN_TEST(test_apply_temperature_calibration_returns_false_when_missing);
    RUN_TEST(test_magnetometer_calibration_set_get_and_clear);
    RUN_TEST(test_accelerometer_calibration_set_get_and_clear);
    RUN_TEST(test_apply_accelerometer_calibration_uses_driver_hook);
    RUN_TEST(test_apply_accelerometer_calibration_returns_false_when_missing);
    RUN_TEST(test_boot_counter_set_get_and_increment);
    RUN_TEST(test_clear_resets_all_in_memory_values);
    RUN_TEST(test_save_then_load_round_trip);
    RUN_TEST(test_bme280_calibration_uses_short_key_bme);
    RUN_TEST(test_load_reads_micropython_json);
    RUN_TEST(test_save_and_load_config_longer_than_256_bytes);
    RUN_TEST(test_save_rejects_config_larger_than_zone);
    RUN_TEST(test_save_refuses_the_values_that_are_not_storable);
    RUN_TEST(test_save_succeeds_once_the_invalid_value_is_cleared);
    RUN_TEST(test_load_rejects_truncated_json);
    RUN_TEST(test_is_empty_tracks_every_field);
    RUN_TEST(test_load_of_empty_zone_gives_empty_config);
    RUN_TEST(test_load_of_stored_zone_is_not_empty);
    RUN_TEST(test_legacy_firmware_is_refused_without_locking_it_up);
    RUN_TEST(test_last_save_error_is_none_before_any_save);
    RUN_TEST(test_last_save_error_is_none_after_a_successful_save);
    RUN_TEST(test_save_without_config_zone_reports_it);
    RUN_TEST(test_save_reports_a_failed_erase);
    RUN_TEST(test_save_reports_a_write_that_failed_after_the_erase);
    RUN_TEST(test_save_again_after_a_failed_write_restores_the_zone);
    RUN_TEST(test_save_error_text_names_every_error);
    RUN_TEST(test_save_error_zone_may_be_lost_only_after_the_erase_started);
    RUN_TEST(test_microphone_calibration_round_trip);
    RUN_TEST(test_microphone_calibration_reads_micropython_json);
    RUN_TEST(test_microphone_calibration_clear);
    RUN_TEST(test_microphone_entry_malformed);
    RUN_TEST(test_apply_microphone_calibration_uses_level_offset);
    RUN_TEST(test_other_entries_survive_microphone);
    RUN_TEST(test_unturned_magnetometer_axis_accepts_a_turned_board);
    RUN_TEST(test_unturned_magnetometer_axis_names_the_first_short_axis);
    RUN_TEST(test_unturned_magnetometer_axis_refuses_the_neutral_and_invalid_scales);
    RUN_TEST(test_json_text_of_every_field);
    RUN_TEST(test_json_text_of_an_empty_config);
    RUN_TEST(test_json_text_of_the_integer_limits);
    RUN_TEST(test_json_text_of_the_floats);
    RUN_TEST(test_json_text_of_many_floats);
    return UNITY_END();
}
