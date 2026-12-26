// SPDX-License-Identifier: GPL-3.0-or-later

/*
 * Hardware unit tests: the devices of the internal I2C bus, per release.
 *
 * The release comes from Steami.release(): a STEAMI_BOARD_V1x define, then the
 * revision of the board config, then the chips probed on the bus. A probed V1a
 * or V1b reads V1AB and gets the checks common to both. For the full check of
 * one release, force it at build time, for example:
 *
 *   PLATFORMIO_BUILD_FLAGS=-DSTEAMI_BOARD_V1B make test-hardware/board_i2c
 *
 * Sources of the address lists (7-bit addresses):
 * - every release: sensor sheet FP12, expander sheet FP7 and gauge sheet FP3
 *   of the schematics A/A1, B1 and C, and the BOMs VerA, VerB1 and VerC;
 *   steamiChipAddress() for the driver addresses.
 * - 0x3B, DAPLink bridge: DAPLink firmware (steami_i2c.c, I2C2 of the
 *   STM32F103 on PB10/PB11, own address 0x76 in 8-bit format). From index B1
 *   the bus reaches PB10/PB11; on indices A and A1 (V1a) it reaches PB6/PB7,
 *   so a V1a may not answer at 0x3B.
 * - V1a: the BOM VerA lists the APDS-9960, both Wurth sensors, the BME280 and
 *   the BNO055, all wired on the bus by the schematics A and A1; which ones
 *   are fitted on the V1a boards is not confirmed. A V1a carrying the BME280
 *   is probed as a V1c: force STEAMI_BOARD_V1A.
 * - V1b: the BME280 and the BNO055 are crossed out on the schematic B1 and
 *   absent from the BOM VerB1.
 * - V1c: the APDS-9960, the Wurth sensors and the BNO055 are gone from the
 *   schematic C and the BOM VerC.
 */

#include <Arduino.h>
#include <SteamiBoard.h>
#include <Wire.h>
#include <stdio.h>
#include <unity.h>

namespace {

struct I2cDevice {
    uint8_t address;
    const char* name;
};

// Devices of the expected releases, by address.
constexpr I2cDevice kLis2mdl = {0x1E, "LIS2MDL"};
constexpr I2cDevice kMcp23009e = {0x20, "MCP23009E"};
constexpr I2cDevice kBno055 = {0x28, "BNO055"};
constexpr I2cDevice kVl53l1x = {0x29, "VL53L1X"};
constexpr I2cDevice kApds9960 = {0x39, "APDS-9960"};
constexpr I2cDevice kDaplink = {0x3B, "DAPLink bridge"};
constexpr I2cDevice kBq27441 = {0x55, "BQ27441"};
constexpr I2cDevice kWsenPads = {0x5D, "WSEN-PADS"};
constexpr I2cDevice kWsenHids = {0x5F, "WSEN-HIDS"};
constexpr I2cDevice kIsm330dl = {0x6B, "ISM330DL"};
constexpr I2cDevice kBme280 = {0x76, "BME280"};

// Required devices must answer. Optional ones may answer: the BQ27441 only answers with a
// battery connected, and the V1a parts are listed in its BOM but their fitting is unconfirmed.
constexpr I2cDevice kV1aRequired[] = {kLis2mdl, kMcp23009e, kVl53l1x, kIsm330dl};
constexpr I2cDevice kV1aOptional[] = {kBno055,   kApds9960, kDaplink, kBq27441,
                                      kWsenPads, kWsenHids, kBme280};

constexpr I2cDevice kV1bRequired[] = {kLis2mdl, kMcp23009e, kVl53l1x,  kApds9960,
                                      kDaplink, kWsenPads,  kWsenHids, kIsm330dl};
constexpr I2cDevice kV1bOptional[] = {kBq27441};

constexpr I2cDevice kV1cRequired[] = {kLis2mdl, kMcp23009e, kVl53l1x, kDaplink, kIsm330dl, kBme280};
constexpr I2cDevice kV1cOptional[] = {kBq27441};

struct DeviceList {
    const I2cDevice* devices;
    size_t count;
};

struct ReleaseDevices {
    DeviceList required;
    DeviceList optional;
};

template <size_t N>
constexpr DeviceList listOf(const I2cDevice (&devices)[N]) {
    return {devices, N};
}

bool devicesFor(SteamiRelease release, ReleaseDevices& out) {
    switch (release) {
        case SteamiRelease::V1A:
        case SteamiRelease::V1AB:
            // A probed V1a or V1b: the V1b lists are within the V1a ones, so the devices required
            // on both releases are the V1a required ones, and any other one is a V1a optional one.
            // Same lists as board_i2c_scan of micropython-steami-lib on a board probed as V1a/V1b
            // (steamicc/micropython-steami-lib#627): force STEAMI_BOARD_V1B to check a V1b fully.
            out = {listOf(kV1aRequired), listOf(kV1aOptional)};
            return true;
        case SteamiRelease::V1B:
            out = {listOf(kV1bRequired), listOf(kV1bOptional)};
            return true;
        case SteamiRelease::V1C:
            out = {listOf(kV1cRequired), listOf(kV1cOptional)};
            return true;
        default:
            return false;
    }
}

// The addresses a device may have. The others are reserved: on a V1b something acknowledges 0x7E,
// the I3C broadcast address, and the devices then stop answering until the bus is started again.
constexpr uint8_t kFirstAddress = 0x08;
constexpr uint8_t kLastAddress = 0x77;

bool contains(const DeviceList& list, uint8_t address) {
    for (size_t i = 0; i < list.count; i++) {
        if (list.devices[i].address == address) {
            return true;
        }
    }
    return false;
}

bool deviceResponds(uint8_t address) {
    TwoWire& bus = Steami.wire();
    bus.beginTransmission(address);
    return bus.endTransmission() == 0;
}

// The devices of the release Steami detects; fails the test when the release is unknown.
bool releaseDevices(ReleaseDevices& out) {
    const SteamiRelease release = Steami.release();
    if (!devicesFor(release, out)) {
        TEST_FAIL_MESSAGE(
            "unknown release: force it with -DSTEAMI_BOARD_V1A, -DSTEAMI_BOARD_V1B or "
            "-DSTEAMI_BOARD_V1C");
        return false;
    }
    char line[64];
    snprintf(line, sizeof(line), "release %s", Steami.releaseName());
    TEST_MESSAGE(line);
    return true;
}

}  // namespace

void test_expected_i2c_devices_respond() {
    ReleaseDevices expected{};
    if (!releaseDevices(expected)) {
        return;
    }

    char message[64];
    for (size_t i = 0; i < expected.required.count; i++) {
        const I2cDevice& device = expected.required.devices[i];
        snprintf(message, sizeof(message), "%s (0x%02X) did not respond", device.name,
                 device.address);
        TEST_ASSERT_TRUE_MESSAGE(deviceResponds(device.address), message);
    }
}

void test_no_unexpected_i2c_devices() {
    ReleaseDevices expected{};
    if (!releaseDevices(expected)) {
        return;
    }

    char message[64];
    for (uint8_t address = kFirstAddress; address <= kLastAddress; address++) {
        if (!deviceResponds(address)) {
            continue;
        }
        const bool known =
            contains(expected.required, address) || contains(expected.optional, address);
        snprintf(message, sizeof(message), "unexpected I2C device at 0x%02X", address);
        TEST_ASSERT_TRUE_MESSAGE(known, message);
    }
}

// Every chip the library routes a function to on this release is in the lists, at the
// address of steamiChipAddress().
void test_routed_chips_are_listed() {
    ReleaseDevices expected{};
    if (!releaseDevices(expected)) {
        return;
    }
    const SteamiRelease release = Steami.release();

    char message[80];
    for (uint8_t f = 0; f < static_cast<uint8_t>(SteamiFunction::COUNT); f++) {
        const SteamiFunction function = static_cast<SteamiFunction>(f);
        for (uint8_t i = 0;; i++) {
            const SteamiChip chip = steamiRoute(release, function, i);
            if (chip == SteamiChip::NONE) {
                break;
            }
            const uint8_t address = steamiChipAddress(chip);
            if (address == 0) {
                continue;  // the displays and the microphone are not on the I2C bus
            }
            snprintf(message, sizeof(message), "%s (0x%02X) is routed but not listed",
                     steamiChipName(chip), address);
            TEST_ASSERT_TRUE_MESSAGE(
                contains(expected.required, address) || contains(expected.optional, address),
                message);
        }
    }
}

void setup() {
    delay(2000);

    Steami.wire();  // begins the internal I2C bus

    // MCP23009E must be released from reset before scanning.
    pinMode(RST_EXPANDER, OUTPUT);
    digitalWrite(RST_EXPANDER, HIGH);
    delay(10);

    UNITY_BEGIN();
    RUN_TEST(test_expected_i2c_devices_respond);
    RUN_TEST(test_no_unexpected_i2c_devices);
    RUN_TEST(test_routed_chips_are_listed);
    UNITY_END();
}

void loop() {}
