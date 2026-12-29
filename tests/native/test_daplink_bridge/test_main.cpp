// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include <cstring>

#include "FakeDaplinkBridge.h"
#include "SteamiDaplinkBridge.h"
#include "Wire.h"
#include "driver_checks.h"

constexpr uint8_t ADDR = DAPLINK_BRIDGE_DEFAULT_ADDR;

static void preloadDeviceId(bool valid = true) {
    Wire.setRegister(ADDR, DAPLINK_BRIDGE_CMD_WHO_AM_I, valid ? DAPLINK_BRIDGE_WHO_AM_I : 0x42);
}

static void preloadStatus(bool busy) {
    Wire.setRegister(ADDR, DAPLINK_BRIDGE_REG_STATUS, busy ? DAPLINK_BRIDGE_STATUS_BUSY : 0x00);
}

static void preloadError(uint8_t value) {
    Wire.setRegister(ADDR, DAPLINK_BRIDGE_REG_ERROR, value);
}

SteamiDaplinkBridge bridge;

void setUp(void) {
    Wire = TwoWire();
    preloadDeviceId();
    preloadStatus(false);
    preloadError(0);
    bridge = SteamiDaplinkBridge();
}

void tearDown(void) {}

void test_begin_detects_device(void) {
    check_begin(bridge);
}

void test_begin_rejects_wrong_who_am_i(void) {
    preloadDeviceId(false);
    TEST_ASSERT_FALSE(bridge.begin());
}

void test_device_id_returns_who_am_i(void) {
    check_who_am_i(bridge, DAPLINK_BRIDGE_WHO_AM_I);
}

void test_busy_reflects_status_register(void) {
    preloadStatus(true);
    TEST_ASSERT_TRUE(bridge.busy());

    preloadStatus(false);
    TEST_ASSERT_FALSE(bridge.busy());
}

void test_write_config_rejects_offset_at_or_past_end(void) {
    bridge.begin();
    const uint8_t payload[1] = {0x42};
    TEST_ASSERT_FALSE(bridge.writeConfig(payload, 1, DAPLINK_BRIDGE_CONFIG_SIZE));
}

void test_write_config_rejects_payload_overflowing_zone(void) {
    bridge.begin();
    const uint8_t payload[2] = {0x01, 0x02};
    // Last valid offset is CONFIG_SIZE - 1; writing 2 bytes there overflows.
    TEST_ASSERT_FALSE(
        bridge.writeConfig(payload, 2, static_cast<uint16_t>(DAPLINK_BRIDGE_CONFIG_SIZE - 1)));
}

// ---------------------------------------------------------------------
// Config zone protocol, against a model of the bridge firmware
// ---------------------------------------------------------------------

static FakeDaplinkBridge& attachFirmware() {
    static FakeDaplinkBridge firmware;
    firmware = FakeDaplinkBridge();
    Wire.attachDevice(ADDR, &firmware);
    return firmware;
}

static void fillPattern(uint8_t* buf, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        buf[i] = static_cast<uint8_t>('A' + (i % 26));
    }
}

void test_write_config_sends_fixed_32_byte_frames(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();

    TEST_ASSERT_TRUE(bridge.writeConfig("hello", 0));

    // The firmware only runs WRITE_CONFIG after 31 argument bytes: a
    // shorter frame would be silently ignored.
    TEST_ASSERT_EQUAL_INT(1, firmware.writeFrameLengths.size());
    TEST_ASSERT_EQUAL_INT(32, firmware.writeFrameLengths[0]);
    TEST_ASSERT_EQUAL_INT(0, firmware.ignoredFrames);
    TEST_ASSERT_EQUAL_STRING_LEN("hello", reinterpret_cast<const char*>(firmware.zone.data()), 5);
    TEST_ASSERT_EQUAL_HEX8(0xFF, firmware.zone[5]);
}

void test_write_config_chunks_long_payload(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();

    constexpr size_t kPayloadLen = DAPLINK_BRIDGE_MAX_WRITE_CHUNK + 5;
    uint8_t payload[kPayloadLen];
    fillPattern(payload, kPayloadLen);

    TEST_ASSERT_TRUE(bridge.writeConfig(payload, kPayloadLen, 10));

    TEST_ASSERT_EQUAL_INT(2, firmware.writeFrameLengths.size());
    TEST_ASSERT_EQUAL_HEX8_ARRAY(payload, firmware.zone.data() + 10, kPayloadLen);
    TEST_ASSERT_EQUAL_HEX8(0xFF, firmware.zone[10 + kPayloadLen]);
}

void test_write_config_returns_false_on_device_error(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();
    firmware.failWrites = true;
    TEST_ASSERT_FALSE(bridge.writeConfig("x", 0));
}

void test_config_failure_is_seen_however_long_the_task_is(void) {
    for (uint32_t ms = 0; ms <= 80; ms += 5) {
        FakeDaplinkBridge& firmware = attachFirmware();
        TEST_ASSERT_TRUE(bridge.hasConfigZone());
        firmware.configTaskMs = ms;
        firmware.failWrites = true;
        TEST_ASSERT_FALSE(bridge.writeConfig("x", 0));
        TEST_ASSERT_FALSE(bridge.clearConfig());
        firmware.failWrites = false;
        TEST_ASSERT_TRUE(bridge.writeConfig("x", 0));
        TEST_ASSERT_TRUE(bridge.clearConfig());
    }
}

// Faults of the line seen from the config commands

static FakeDaplinkBridge& attachVersionFirmware() {
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.versionFirmware = true;
    TEST_ASSERT_TRUE(bridge.hasConfigZone());
    return firmware;
}

void test_config_write_survives_error_reads_without_answer(void) {
    using Answer = FakeDaplinkBridge::Answer;
    for (const Answer fault : {Answer::LOST, Answer::NOT_READY}) {
        for (size_t position = 0; position < 4; ++position) {
            FakeDaplinkBridge& firmware = attachVersionFirmware();
            // One faulty read in four, for as long as the test lasts.
            for (size_t i = 0; i < 80; ++i) {
                firmware.errorAnswers.push_back(i % 4 == position ? fault : Answer::ANSWERED);
            }
            uint8_t payload[100];
            fillPattern(payload, sizeof(payload));
            TEST_ASSERT_TRUE(bridge.writeConfig(payload, sizeof(payload)));
            TEST_ASSERT_EQUAL_HEX8_ARRAY(payload, firmware.zone.data(), sizeof(payload));
            TEST_ASSERT_TRUE(bridge.clearConfig());
            TEST_ASSERT_EQUAL_HEX8(0xFF, firmware.zone[0]);
        }
    }
}

void test_config_write_fails_when_the_error_register_never_answers(void) {
    FakeDaplinkBridge& firmware = attachVersionFirmware();
    firmware.errorAnswers.assign(5000, FakeDaplinkBridge::Answer::LOST);
    TEST_ASSERT_FALSE(bridge.writeConfig("x"));
    TEST_ASSERT_FALSE(bridge.clearConfig());
}

void test_config_write_survives_reads_the_master_abandons(void) {
    for (const uint32_t stuckMs : {0, 510}) {
        FakeDaplinkBridge& firmware = attachVersionFirmware();
        firmware.configTaskMs = 180;
        firmware.masterTimeoutMs = 100;
        firmware.stuckMs = stuckMs;
        TEST_ASSERT_TRUE(bridge.writeConfig("hello"));
        TEST_ASSERT_EQUAL_STRING_LEN("hello", reinterpret_cast<const char*>(firmware.zone.data()),
                                     5);
        TEST_ASSERT_TRUE(bridge.clearConfig());
        TEST_ASSERT_EQUAL_HEX8(0xFF, firmware.zone[0]);
    }
}

void test_old_error_does_not_fail_a_config_command(void) {
    FakeDaplinkBridge& firmware = attachVersionFirmware();
    firmware.error = DAPLINK_BRIDGE_ERROR_BAD_PARAM;
    TEST_ASSERT_TRUE(bridge.writeConfig("x"));
    firmware.error = DAPLINK_BRIDGE_ERROR_BAD_PARAM;
    TEST_ASSERT_TRUE(bridge.clearConfig());
}

void test_clear_config_waits_for_a_bridge_whose_status_lies(void) {
    // A write is still running. A STATUS of 0x00 looks idle, but this firmware always sets bit 0:
    // the bridge would drop CLEAR_CONFIG without any error bit.
    FakeDaplinkBridge& firmware = attachVersionFirmware();
    firmware.configTaskMs = 60;
    uint8_t args[DAPLINK_BRIDGE_MAX_ARGS] = {0, 0, 28};
    fillPattern(&args[3], 28);
    TEST_ASSERT_TRUE(bridge.sendCommand(DAPLINK_BRIDGE_CMD_WRITE_CONFIG, args, sizeof(args)));
    firmware.zeroStatuses = 1;

    TEST_ASSERT_TRUE(bridge.clearConfig());
    TEST_ASSERT_EQUAL_INT(0, firmware.droppedCommands);
    TEST_ASSERT_EQUAL_HEX8(0xFF, firmware.zone[0]);
}

void test_status_without_the_version_bit_is_not_idle(void) {
    FakeDaplinkBridge& firmware = attachVersionFirmware();
    firmware.zeroStatuses = 1;
    TEST_ASSERT_TRUE(bridge.busy());
    TEST_ASSERT_FALSE(bridge.busy());
}

void test_clear_config_erases_zone(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();
    firmware.store("hello");

    TEST_ASSERT_TRUE(bridge.clearConfig());
    TEST_ASSERT_EQUAL_HEX8(0xFF, firmware.zone[0]);
}

void test_clear_config_returns_false_on_device_error(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();
    firmware.failWrites = true;
    TEST_ASSERT_FALSE(bridge.clearConfig());
}

// ---------------------------------------------------------------------
// Firmwares without the config zone
// ---------------------------------------------------------------------

void test_has_config_zone_on_current_firmware(void) {
    attachFirmware();
    bridge.begin();
    TEST_ASSERT_TRUE(bridge.hasConfigZone());
}

void test_config_zone_probe_runs_once(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();
    firmware.store("hello");

    uint8_t buf[8] = {0};
    TEST_ASSERT_TRUE(bridge.hasConfigZone());
    TEST_ASSERT_EQUAL_INT(5, bridge.readConfig(buf, sizeof(buf)));
    TEST_ASSERT_TRUE(bridge.writeConfig("x", 10));
    TEST_ASSERT_EQUAL_INT(1, firmware.readSectorCommands);
}

void test_stale_device_error_does_not_hide_config_zone(void) {
    // The probe reads (and so clears) the error register before asking
    // for the sector: a stale error must not pass for an old firmware.
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();
    firmware.error = DAPLINK_BRIDGE_ERROR_CMD_FAILED;
    TEST_ASSERT_TRUE(bridge.hasConfigZone());
}

void test_legacy_firmware_has_no_config_zone(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.legacyFirmware = true;
    TEST_ASSERT_TRUE(bridge.begin());
    TEST_ASSERT_FALSE(bridge.hasConfigZone());
}

void test_legacy_firmware_never_receives_config_commands(void) {
    // Sending READ_CONFIG or WRITE_CONFIG to these firmwares locks the
    // F103 up until the board is unplugged.
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.legacyFirmware = true;
    bridge.begin();

    uint8_t buf[32] = {0};
    TEST_ASSERT_EQUAL_INT(0, bridge.readConfig(buf, sizeof(buf)));
    TEST_ASSERT_FALSE(bridge.writeConfig("hello", 0));
    TEST_ASSERT_FALSE(bridge.clearConfig());

    TEST_ASSERT_EQUAL_INT(0, firmware.configCommandsOnLegacy);
    TEST_ASSERT_FALSE(firmware.hung);
    TEST_ASSERT_EQUAL_HEX8(DAPLINK_BRIDGE_WHO_AM_I, bridge.deviceId());
}

void test_config_zone_probe_retried_after_i2c_error(void) {
    attachFirmware();
    bridge.begin();

    Wire.setEndTransmissionResult(2);
    TEST_ASSERT_FALSE(bridge.hasConfigZone());

    Wire.setEndTransmissionResult(0);
    TEST_ASSERT_TRUE(bridge.hasConfigZone());
}

void test_read_config_returns_data_until_first_0xff(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();
    firmware.store("hello");

    uint8_t buf[32] = {0};
    TEST_ASSERT_EQUAL_INT(5, bridge.readConfig(buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING_LEN("hello", reinterpret_cast<char*>(buf), 5);
}

void test_read_config_returns_zero_on_empty_zone(void) {
    attachFirmware();
    bridge.begin();

    uint8_t buf[32] = {0};
    TEST_ASSERT_EQUAL_INT(0, bridge.readConfig(buf, sizeof(buf)));
}

void test_read_config_truncates_to_max_len(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();
    firmware.store("aaaaaaaaaa");

    uint8_t buf[3] = {0};
    TEST_ASSERT_EQUAL_INT(3, bridge.readConfig(buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_HEX8('a', buf[0]);
    TEST_ASSERT_EQUAL_HEX8('a', buf[2]);
}

void test_read_config_reads_past_256_bytes(void) {
    // Regression: each I2C read restarts at the first byte of the bridge
    // TX buffer, so a second read of the same READ_CONFIG block returned
    // byte 0 again instead of byte 255.
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();
    fillPattern(firmware.zone.data(), 600);

    uint8_t buf[DAPLINK_BRIDGE_CONFIG_SIZE] = {0};
    TEST_ASSERT_EQUAL_INT(600, bridge.readConfig(buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(firmware.zone.data(), buf, 600);
    TEST_ASSERT_LESS_OR_EQUAL(DAPLINK_BRIDGE_MAX_READ_LEN, firmware.largestRead);
}

void test_read_config_reaches_end_of_zone(void) {
    // Only offsets up to CONFIG_SIZE - 256 are valid: the tail of the zone
    // is read from the last block, never from an out-of-range offset.
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();
    fillPattern(firmware.zone.data(), DAPLINK_BRIDGE_CONFIG_SIZE);

    uint8_t buf[DAPLINK_BRIDGE_CONFIG_SIZE] = {0};
    TEST_ASSERT_EQUAL_INT(DAPLINK_BRIDGE_CONFIG_SIZE - 1, bridge.readConfig(buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(firmware.zone.data(), buf, DAPLINK_BRIDGE_CONFIG_SIZE - 1);
    TEST_ASSERT_EQUAL_HEX8(0, firmware.error);
}

void test_config_round_trip_of_1000_bytes(void) {
    attachFirmware();
    bridge.begin();

    uint8_t payload[1000];
    fillPattern(payload, sizeof(payload));
    TEST_ASSERT_TRUE(bridge.writeConfig(payload, sizeof(payload), 0));

    uint8_t buf[DAPLINK_BRIDGE_CONFIG_SIZE] = {0};
    TEST_ASSERT_EQUAL_INT(sizeof(payload), bridge.readConfig(buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(payload, buf, sizeof(payload));
}

void test_busy_when_bridge_does_not_answer(void) {
    // A silent bridge must not look idle, or the next command would race
    // the one it is still running.
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.hung = true;
    TEST_ASSERT_TRUE(bridge.busy());
}

void test_device_id_retries_while_bridge_nacks(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.nackAfterReadSector = 5;
    TEST_ASSERT_TRUE(bridge.hasConfigZone());
    TEST_ASSERT_EQUAL_HEX8(DAPLINK_BRIDGE_WHO_AM_I, bridge.deviceId());
}

void test_config_zone_found_when_bridge_nacks_after_probe(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.nackAfterReadSector = 10;
    bridge.begin();
    TEST_ASSERT_TRUE(bridge.hasConfigZone());
}

void test_legacy_firmware_detected_when_bridge_nacks_after_probe(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.legacyFirmware = true;
    firmware.nackAfterReadSector = 10;
    bridge.begin();
    TEST_ASSERT_FALSE(bridge.hasConfigZone());
}

void test_silent_bridge_never_reads_as_config_zone(void) {
    // Regression: failed reads used to return 0, which the probe took for
    // "no error", so a legacy bridge that stopped answering was reported
    // as having a config zone and then sent READ_CONFIG, which locks it up.
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.legacyFirmware = true;
    firmware.nackAfterReadSector = 100000;
    bridge.begin();

    TEST_ASSERT_FALSE(bridge.hasConfigZone());
    uint8_t buf[16] = {0};
    TEST_ASSERT_EQUAL_INT(0, bridge.readConfig(buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_INT(0, firmware.configCommandsOnLegacy);
}

void test_read_config_returns_zero_on_i2c_error(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();
    firmware.store("hello");
    Wire.setEndTransmissionResult(2);

    uint8_t buf[32] = {0};
    TEST_ASSERT_EQUAL_INT(0, bridge.readConfig(buf, sizeof(buf)));
}

void test_read_config_returns_blocks_read_before_an_i2c_error(void) {
    // A failure on a later block keeps the blocks already read (255 bytes
    // each), as the bridge_info example says: the caller cannot tell it from
    // data that ends there.
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();
    fillPattern(firmware.zone.data(), 600);
    firmware.nackReadConfigFrom = 1;  // the second block fails

    uint8_t buf[DAPLINK_BRIDGE_CONFIG_SIZE] = {0};
    TEST_ASSERT_EQUAL_INT(DAPLINK_BRIDGE_MAX_READ_LEN, bridge.readConfig(buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(firmware.zone.data(), buf, DAPLINK_BRIDGE_MAX_READ_LEN);
}

// ---------------------------------------------------------------------
// Firmware version (GET_VERSION, announced by bit 0 of STATUS)
// ---------------------------------------------------------------------

static FakeDaplinkBridge& attachVersionFirmware(uint32_t release, uint32_t date) {
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.versionFirmware = true;
    firmware.release = release;
    firmware.date = date;
    return firmware;
}

void test_firmware_version_on_recent_firmware(void) {
    FakeDaplinkBridge& firmware = attachVersionFirmware(3, 20261125);
    bridge.begin();

    SteamiDaplinkVersion version = {0, 0};
    TEST_ASSERT_TRUE(bridge.firmwareVersion(version));
    TEST_ASSERT_EQUAL_UINT32(3, version.release);
    TEST_ASSERT_EQUAL_UINT32(20261125, version.date);
    TEST_ASSERT_EQUAL_INT(1, firmware.getVersionCommands);
}

void test_firmware_release_name_on_recent_firmware(void) {
    attachVersionFirmware(3, 20261125);
    bridge.begin();

    char name[16] = "x";
    TEST_ASSERT_TRUE(bridge.firmwareReleaseName(name, sizeof(name)));
    TEST_ASSERT_EQUAL_STRING("2026-11-25.3", name);
}

void test_firmware_release_name_of_a_local_build_is_dev(void) {
    attachVersionFirmware(0, 0);
    bridge.begin();

    SteamiDaplinkVersion version = {1, 1};
    TEST_ASSERT_TRUE(bridge.firmwareVersion(version));
    TEST_ASSERT_EQUAL_UINT32(0, version.release);
    TEST_ASSERT_EQUAL_UINT32(0, version.date);

    char name[16] = "x";
    TEST_ASSERT_TRUE(bridge.firmwareReleaseName(name, sizeof(name)));
    TEST_ASSERT_EQUAL_STRING("dev", name);
}

void test_firmware_release_name_needs_room_for_the_terminator(void) {
    attachVersionFirmware(3, 20261125);
    bridge.begin();

    char name[16] = "x";
    // "2026-11-25.3" is 12 characters: 12 bytes cannot hold its '\0'.
    TEST_ASSERT_FALSE(bridge.firmwareReleaseName(name, 12));
    TEST_ASSERT_EQUAL_STRING("", name);
    TEST_ASSERT_TRUE(bridge.firmwareReleaseName(name, 13));
    TEST_ASSERT_EQUAL_STRING("2026-11-25.3", name);
    TEST_ASSERT_FALSE(bridge.firmwareReleaseName(nullptr, 16));
    TEST_ASSERT_FALSE(bridge.firmwareReleaseName(name, 0));
}

void test_firmware_release_name_fits_24_bytes(void) {
    attachVersionFirmware(UINT32_MAX, UINT32_MAX);
    bridge.begin();

    char name[24] = "x";
    TEST_ASSERT_TRUE(bridge.firmwareReleaseName(name, sizeof(name)));
    TEST_ASSERT_EQUAL_STRING("429496-72-95.4294967295", name);
}

void test_firmware_version_support_is_checked_once(void) {
    // STATUS is read once; the version itself is read at each call, so a
    // later call sees the current answer.
    FakeDaplinkBridge& firmware = attachVersionFirmware(3, 20261125);
    bridge.begin();

    SteamiDaplinkVersion version = {0, 0};
    TEST_ASSERT_TRUE(bridge.firmwareVersion(version));
    const size_t statusReads = firmware.statusCommands;
    firmware.release = 4;
    TEST_ASSERT_TRUE(bridge.firmwareVersion(version));
    char name[16] = "";
    TEST_ASSERT_TRUE(bridge.firmwareReleaseName(name, sizeof(name)));

    TEST_ASSERT_EQUAL_UINT32(4, version.release);
    TEST_ASSERT_EQUAL_STRING("2026-11-25.4", name);
    TEST_ASSERT_EQUAL_INT(3, firmware.getVersionCommands);
    TEST_ASSERT_EQUAL_INT(statusReads, firmware.statusCommands);
}

void test_no_firmware_version_on_current_firmware(void) {
    // The released firmwares leave bit 0 of STATUS at 0: they would ignore
    // GET_VERSION and then hold the bus on the read that follows.
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();

    SteamiDaplinkVersion version = {7, 7};
    char name[16] = "x";
    TEST_ASSERT_FALSE(bridge.firmwareVersion(version));
    TEST_ASSERT_FALSE(bridge.firmwareReleaseName(name, sizeof(name)));
    TEST_ASSERT_EQUAL_STRING("", name);
    TEST_ASSERT_EQUAL_UINT32(7, version.release);
    TEST_ASSERT_EQUAL_INT(0, firmware.getVersionCommands);
}

void test_no_firmware_version_on_legacy_firmware(void) {
    FakeDaplinkBridge& firmware = attachFirmware();
    firmware.legacyFirmware = true;
    bridge.begin();

    SteamiDaplinkVersion version = {0, 0};
    TEST_ASSERT_FALSE(bridge.firmwareVersion(version));
    TEST_ASSERT_FALSE(bridge.hasConfigZone());
    TEST_ASSERT_FALSE(bridge.firmwareVersion(version));

    TEST_ASSERT_EQUAL_INT(0, firmware.getVersionCommands);
    TEST_ASSERT_FALSE(firmware.hung);
    TEST_ASSERT_EQUAL_HEX8(DAPLINK_BRIDGE_WHO_AM_I, bridge.deviceId());
}

void test_missing_firmware_version_is_kept(void) {
    // A clean STATUS without bit 0 is a definite answer: STATUS is not read
    // again, and GET_VERSION is never sent.
    FakeDaplinkBridge& firmware = attachFirmware();
    bridge.begin();

    SteamiDaplinkVersion version = {0, 0};
    TEST_ASSERT_FALSE(bridge.firmwareVersion(version));
    const size_t statusReads = firmware.statusCommands;
    firmware.versionFirmware = true;
    TEST_ASSERT_FALSE(bridge.firmwareVersion(version));
    TEST_ASSERT_EQUAL_INT(statusReads, firmware.statusCommands);
    TEST_ASSERT_EQUAL_INT(0, firmware.getVersionCommands);
}

void test_mute_bridge_has_no_firmware_version(void) {
    // A mute bridge reads 0xFF, bit 0 included: BUSY rules it out. The
    // answer is unknown, so the next call asks again.
    FakeDaplinkBridge& firmware = attachVersionFirmware(3, 20261125);
    firmware.muteAnswers = true;

    SteamiDaplinkVersion version = {0, 0};
    TEST_ASSERT_FALSE(bridge.firmwareVersion(version));
    TEST_ASSERT_EQUAL_INT(0, firmware.getVersionCommands);

    firmware.muteAnswers = false;
    TEST_ASSERT_TRUE(bridge.firmwareVersion(version));
    TEST_ASSERT_EQUAL_UINT32(3, version.release);
}

void test_firmware_version_retried_after_i2c_error(void) {
    FakeDaplinkBridge& firmware = attachVersionFirmware(3, 20261125);
    bridge.begin();

    SteamiDaplinkVersion version = {0, 0};
    Wire.setEndTransmissionResult(2);
    TEST_ASSERT_FALSE(bridge.firmwareVersion(version));

    Wire.setEndTransmissionResult(0);
    TEST_ASSERT_TRUE(bridge.firmwareVersion(version));
    TEST_ASSERT_EQUAL_UINT32(20261125, version.date);
    TEST_ASSERT_EQUAL_INT(1, firmware.getVersionCommands);
}

void test_firmware_version_waits_for_a_busy_bridge(void) {
    // A bridge busy for a short while (here READ_SECTOR, two ticks) is
    // waited for, as MicroPython does: the guard then reads the idle
    // STATUS, and GET_VERSION only goes out after it.
    FakeDaplinkBridge& firmware = attachVersionFirmware(3, 20261125);
    bridge.begin();
    const uint8_t sector[2] = {0x00, 0x00};
    TEST_ASSERT_TRUE(bridge.sendCommand(DAPLINK_BRIDGE_CMD_READ_SECTOR, sector, sizeof(sector)));
    TEST_ASSERT_TRUE(bridge.busy());

    SteamiDaplinkVersion version = {0, 0};
    TEST_ASSERT_TRUE(bridge.firmwareVersion(version));
    TEST_ASSERT_EQUAL_UINT32(3, version.release);
    TEST_ASSERT_EQUAL_UINT32(20261125, version.date);
    TEST_ASSERT_EQUAL_INT(1, firmware.getVersionCommands);
}

void test_bridge_busy_too_long_has_no_firmware_version_yet(void) {
    // Still busy after DAPLINK_BRIDGE_PROBE_TIMEOUT_MS: unknown, so no
    // GET_VERSION, and nothing kept: the next call asks again.
    FakeDaplinkBridge& firmware = attachVersionFirmware(3, 20261125);
    bridge.begin();
    firmware.stuckBusy = true;

    SteamiDaplinkVersion version = {7, 7};
    const uint32_t start = millis();
    TEST_ASSERT_FALSE(bridge.firmwareVersion(version));
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(DAPLINK_BRIDGE_PROBE_TIMEOUT_MS, millis() - start);
    TEST_ASSERT_EQUAL_UINT32(7, version.release);
    TEST_ASSERT_EQUAL_INT(0, firmware.getVersionCommands);

    firmware.stuckBusy = false;
    TEST_ASSERT_TRUE(bridge.firmwareVersion(version));
    TEST_ASSERT_EQUAL_UINT32(3, version.release);
    TEST_ASSERT_EQUAL_INT(1, firmware.getVersionCommands);
}

void test_firmware_version_rejects_a_bad_mark(void) {
    FakeDaplinkBridge& firmware = attachVersionFirmware(3, 20261125);
    firmware.versionMark[3] = '2';
    bridge.begin();

    SteamiDaplinkVersion version = {7, 7};
    char name[16] = "x";
    TEST_ASSERT_FALSE(bridge.firmwareVersion(version));
    TEST_ASSERT_EQUAL_UINT32(7, version.release);
    TEST_ASSERT_FALSE(bridge.firmwareReleaseName(name, sizeof(name)));
    TEST_ASSERT_EQUAL_STRING("", name);

    // Not kept: STATUS is checked again and a good answer later is read.
    firmware.versionMark[3] = '1';
    TEST_ASSERT_TRUE(bridge.firmwareVersion(version));
    TEST_ASSERT_EQUAL_UINT32(3, version.release);
}

void test_recent_firmware_has_config_zone_without_probe(void) {
    FakeDaplinkBridge& firmware = attachVersionFirmware(3, 20261125);
    bridge.begin();

    TEST_ASSERT_TRUE(bridge.hasConfigZone());
    TEST_ASSERT_EQUAL_INT(0, firmware.readSectorCommands);

    firmware.store("hello");
    uint8_t buf[8] = {0};
    TEST_ASSERT_EQUAL_INT(5, bridge.readConfig(buf, sizeof(buf)));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_begin_detects_device);
    RUN_TEST(test_begin_rejects_wrong_who_am_i);
    RUN_TEST(test_device_id_returns_who_am_i);
    RUN_TEST(test_busy_reflects_status_register);
    RUN_TEST(test_write_config_rejects_offset_at_or_past_end);
    RUN_TEST(test_write_config_rejects_payload_overflowing_zone);
    RUN_TEST(test_write_config_sends_fixed_32_byte_frames);
    RUN_TEST(test_write_config_chunks_long_payload);
    RUN_TEST(test_write_config_returns_false_on_device_error);
    RUN_TEST(test_config_failure_is_seen_however_long_the_task_is);
    RUN_TEST(test_config_write_survives_error_reads_without_answer);
    RUN_TEST(test_config_write_fails_when_the_error_register_never_answers);
    RUN_TEST(test_config_write_survives_reads_the_master_abandons);
    RUN_TEST(test_old_error_does_not_fail_a_config_command);
    RUN_TEST(test_clear_config_waits_for_a_bridge_whose_status_lies);
    RUN_TEST(test_status_without_the_version_bit_is_not_idle);
    RUN_TEST(test_clear_config_erases_zone);
    RUN_TEST(test_clear_config_returns_false_on_device_error);
    RUN_TEST(test_has_config_zone_on_current_firmware);
    RUN_TEST(test_config_zone_probe_runs_once);
    RUN_TEST(test_stale_device_error_does_not_hide_config_zone);
    RUN_TEST(test_legacy_firmware_has_no_config_zone);
    RUN_TEST(test_legacy_firmware_never_receives_config_commands);
    RUN_TEST(test_config_zone_probe_retried_after_i2c_error);
    RUN_TEST(test_read_config_returns_data_until_first_0xff);
    RUN_TEST(test_read_config_returns_zero_on_empty_zone);
    RUN_TEST(test_read_config_truncates_to_max_len);
    RUN_TEST(test_read_config_reads_past_256_bytes);
    RUN_TEST(test_read_config_reaches_end_of_zone);
    RUN_TEST(test_config_round_trip_of_1000_bytes);
    RUN_TEST(test_busy_when_bridge_does_not_answer);
    RUN_TEST(test_device_id_retries_while_bridge_nacks);
    RUN_TEST(test_config_zone_found_when_bridge_nacks_after_probe);
    RUN_TEST(test_legacy_firmware_detected_when_bridge_nacks_after_probe);
    RUN_TEST(test_silent_bridge_never_reads_as_config_zone);
    RUN_TEST(test_read_config_returns_zero_on_i2c_error);
    RUN_TEST(test_read_config_returns_blocks_read_before_an_i2c_error);
    RUN_TEST(test_firmware_version_on_recent_firmware);
    RUN_TEST(test_firmware_release_name_on_recent_firmware);
    RUN_TEST(test_firmware_release_name_of_a_local_build_is_dev);
    RUN_TEST(test_firmware_release_name_needs_room_for_the_terminator);
    RUN_TEST(test_firmware_release_name_fits_24_bytes);
    RUN_TEST(test_firmware_version_support_is_checked_once);
    RUN_TEST(test_no_firmware_version_on_current_firmware);
    RUN_TEST(test_no_firmware_version_on_legacy_firmware);
    RUN_TEST(test_missing_firmware_version_is_kept);
    RUN_TEST(test_mute_bridge_has_no_firmware_version);
    RUN_TEST(test_firmware_version_retried_after_i2c_error);
    RUN_TEST(test_firmware_version_waits_for_a_busy_bridge);
    RUN_TEST(test_bridge_busy_too_long_has_no_firmware_version_yet);
    RUN_TEST(test_firmware_version_rejects_a_bad_mark);
    RUN_TEST(test_recent_firmware_has_config_zone_without_probe);
    return UNITY_END();
}
