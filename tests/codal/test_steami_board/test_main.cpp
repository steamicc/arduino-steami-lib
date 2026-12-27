// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the board: the release found on the bus of codal::STeaMi, the chips behind each
// quantity, the display, and several fibers at once. The board itself is tested in
// tests/native/test_steami_board.

#include <STeaMi.h>
#include <SteamiAccelerometer.h>
#include <SteamiBoard.h>
#include <SteamiDisplay.h>
#include <SteamiHumidity.h>
#include <SteamiLight.h>
#include <SteamiPressure.h>
#include <SteamiTemperature.h>
#include <string.h>
#include <unity.h>

#include <memory>
#include <string>
#include <vector>

#include "FakeCodal.h"
#include "FakeDaplinkBridge.h"
#include "FakeFibers.h"
#include "steami_fake_chips.h"
#include "steami_fake_ism330dl.h"

using codal::fakeTimer;

static std::unique_ptr<codal::STeaMi> steami;
static FakeDaplinkBridge firmware;
static std::vector<std::string> lines;

static void capture(const char* line) {
    lines.push_back(line);
}

static bool logged(const char* text) {
    for (const auto& line : lines) {
        if (line.find(text) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// Steami is a global object, as in a program: end() gives it back its first state, but it keeps
// the bus of the first test. So the STeaMi lives as long as the tests, with a new bus each time.
void setUp() {
    Steami.end();
    Steami.setLogger(&capture);
    fakeTimer = codal::FakeTimer();
    firmware = FakeDaplinkBridge();
    lines.clear();
    if (!steami) {
        steami = std::make_unique<codal::STeaMi>();
    }
    steami->io = codal::STeaMiIO();
    steami->serial = codal::FakeSerial();
    steami->i2cInt = codal::STM32I2C();
    steami->spiInt = codal::STM32SPI(steami->io.misoDisplay, steami->io.csDisplay);
}
void tearDown() {}

static void attachConfig(const char* json) {
    steami->i2cInt.attachDevice(DAPLINK_BRIDGE_DEFAULT_ADDR, &firmware);
    firmware.store(json);
}

static size_t framesTo(uint8_t address) {
    size_t count = 0;
    for (const auto& frame : steami->i2cInt.frames) {
        count += frame.address == address << 1 ? 1 : 0;
    }
    return count;
}

// ---------------------------------------------------------------- Release

void test_the_config_zone_gives_a_v1c_without_a_probe() {
    attachConfig("{\"rev\":131}");
    TEST_ASSERT_TRUE(Steami.begin());
    TEST_ASSERT_TRUE(Steami.isV1c());
    TEST_ASSERT_TRUE(Steami.origin() == SteamiOrigin::CONFIG);
    TEST_ASSERT_EQUAL(0, framesTo(0x76));
    TEST_ASSERT_EQUAL_STRING("[STeaMi] Board V1c (read from the board config, revision 131)",
                             lines.at(0).c_str());
}

void test_the_config_zone_gives_a_v1b() {
    attachConfig("{\"rev\":121}");
    TEST_ASSERT_TRUE(Steami.release() == SteamiRelease::V1B);
    TEST_ASSERT_TRUE(Steami.isV1ab());
}

void test_without_a_config_zone_the_sensors_tell_the_release() {
    steamiFakeBme280ChipId(steami->i2cInt);
    TEST_ASSERT_TRUE(Steami.isV1c());
    TEST_ASSERT_TRUE(Steami.origin() == SteamiOrigin::PROBE);

    Steami.end();
    steami->i2cInt = codal::STM32I2C();
    steamiFakeWsenHidsWhoAmI(steami->i2cInt);
    TEST_ASSERT_TRUE(Steami.release() == SteamiRelease::V1AB);
}

void test_an_old_firmware_gets_no_config_command() {
    attachConfig("");
    firmware.legacyFirmware = true;
    steamiFakeBme280ChipId(steami->i2cInt);
    TEST_ASSERT_TRUE(Steami.isV1c());
    TEST_ASSERT_EQUAL(0, firmware.configCommandsOnLegacy);
}

void test_a_forced_release_makes_no_traffic() {
    TEST_ASSERT_TRUE(Steami.begin(SteamiRelease::V1B));
    TEST_ASSERT_TRUE(Steami.isV1ab());
    TEST_ASSERT_EQUAL(0, steami->i2cInt.frames.size());
}

void test_an_unknown_board_says_so() {
    TEST_ASSERT_FALSE(Steami.begin());
    TEST_ASSERT_TRUE(logged("(E01)"));
    TEST_ASSERT_NULL(Steami.display());
}

// ---------------------------------------------------------------- Quantities

void test_the_climate_comes_from_the_bme280_on_a_v1c() {
    attachConfig("{\"rev\":131}");
    steamiFakeBme280(steami->i2cInt);
    SteamiTemperature temperature;
    SteamiHumidity humidity;
    SteamiPressure pressure;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 25.08f, temperature.read());
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 55.35f, humidity.read());
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 1006.53f, pressure.read());
    TEST_ASSERT_EQUAL_STRING("BME280", temperature.chip());
}

void test_the_same_program_uses_the_wsen_on_a_v1b() {
    attachConfig("{\"rev\":121}");
    steamiFakeWsenHids(steami->i2cInt, 21.5f, 40.0f);
    steamiFakeWsenPads(steami->i2cInt, 21.0f, 1010.0f);
    SteamiTemperature temperature;
    SteamiPressure pressure;
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 21.5f, temperature.read());
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 1010.0f, pressure.read());
    TEST_ASSERT_EQUAL_STRING("WSEN-HIDS", temperature.chip());
    TEST_ASSERT_EQUAL_STRING("WSEN-PADS", pressure.chip());
    TEST_ASSERT_EQUAL(0, framesTo(0x76));
}

void test_the_light_is_not_on_a_v1c() {
    attachConfig("{\"rev\":131}");
    SteamiLight light;
    TEST_ASSERT_FALSE(light.begin());
    TEST_ASSERT_TRUE(light.status() == SteamiStatus::NOT_ON_THIS_BOARD);
    TEST_ASSERT_TRUE(logged("SteamiLight: this STeaMi is a V1c"));
    TEST_ASSERT_TRUE(logged("(E20)"));
    TEST_ASSERT_EQUAL(0, framesTo(0x39));
}

void test_a_silent_chip_is_reported_once() {
    attachConfig("{\"rev\":131}");
    SteamiTemperature temperature;
    TEST_ASSERT_TRUE(isnan(temperature.read()));
    const size_t count = lines.size();
    TEST_ASSERT_TRUE(logged("(E11)"));
    TEST_ASSERT_TRUE(isnan(temperature.read()));
    TEST_ASSERT_EQUAL(count, lines.size());
}

void test_the_calibration_of_the_config_zone_is_applied() {
    attachConfig("{\"rev\":131,\"tc\":{\"bme\":{\"g\":1,\"o\":-4.7}}}");
    steamiFakeBme280(steami->i2cInt);
    SteamiTemperature temperature;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 25.08f - 4.7f, temperature.read());
    TEST_ASSERT_TRUE(Steami.calibrated(SteamiChip::BME280));
}

void test_the_accelerometer() {
    static SteamiFakeIsm330dl imu;
    attachConfig("{\"rev\":131}");
    steami->i2cInt.attachDevice(ISM330DL_DEFAULT_ADDRESS, &imu);
    SteamiAccelerometer accelerometer;
    TEST_ASSERT_TRUE(accelerometer.begin());
    TEST_ASSERT_EQUAL_STRING("ISM330DL", accelerometer.chip());
}

// The reset goes through the pin of the program, and MENU keeps the interrupt line it shares with
// the expander.
void test_the_expander_uses_the_pin_of_steami_io() {
    attachConfig("{\"rev\":131}");
    steamiFakeMcp23009e(steami->i2cInt, 0xF0);
    TEST_ASSERT_NOT_NULL(Steami.mcp23009e());
    TEST_ASSERT_TRUE(steami->io.resetExpander.levels.size() > 0);
    TEST_ASSERT_EQUAL(1, steami->io.resetExpander.level());
    TEST_ASSERT_EQUAL(0, steami->io.irqExpander.levels.size());
}

// ---------------------------------------------------------------- Display

void test_a_v1c_draws_on_the_color_display() {
    attachConfig("{\"rev\":131}");
    SteamiDisplay display;
    TEST_ASSERT_EQUAL(240, display.width());
    TEST_ASSERT_TRUE(display.isColor());
    TEST_ASSERT_EQUAL(0, steami->spiInt.sent.size());
    TEST_ASSERT_TRUE(display.begin());
    display.clear(STEAMI_BLACK);
    steami->spiInt.sent.clear();
    display.show();
    TEST_ASSERT_TRUE(steami->spiInt.sent.size() >= 240 * 240 * 2);
}

void test_a_v1b_draws_on_the_grey_display() {
    attachConfig("{\"rev\":121}");
    SteamiDisplay display;
    TEST_ASSERT_EQUAL(128, display.width());
    TEST_ASSERT_FALSE(display.isColor());
    TEST_ASSERT_TRUE(display.begin());
    steami->spiInt.sent.clear();
    display.show();
    TEST_ASSERT_TRUE(steami->spiInt.sent.size() >= 128 * 128 / 2);
    TEST_ASSERT_TRUE(steami->spiInt.sent.size() < 128 * 128);
}

// ---------------------------------------------------------------- Messages

// Before steami.serial.init(), the default logger keeps the lines for printInfo().
void test_the_serial_port_must_be_open() {
    TEST_ASSERT_FALSE(steamiSerialLogOpen());
    steami->serial.init(115200);
    TEST_ASSERT_TRUE(steamiSerialLogOpen());
}

void test_print_info_lists_the_chips() {
    attachConfig("{\"rev\":131}");
    steamiFakeBme280(steami->i2cInt);
    Steami.bme280();
    Steami.printInfo();
    TEST_ASSERT_TRUE(logged("BME280 0x76 OK"));
    TEST_ASSERT_TRUE(logged("VL53L1X 0x29 not tried"));
    TEST_ASSERT_TRUE(logged("GC9A01 screen not started"));
    TEST_ASSERT_FALSE(logged("WSEN"));
}

// ---------------------------------------------------------------- Fibers

// The detection sleeps while the bridge works: the second fiber must not see an unknown release,
// nor begin the chip again.
void test_two_fibers_share_the_detection_and_a_chip() {
    attachConfig("{\"rev\":131}");
    steamiFakeBme280(steami->i2cInt);
    TEST_ASSERT_NOT_NULL(Steami.bme280());
    const size_t alone = framesTo(0x76);

    Steami.end();
    steami->i2cInt.frames.clear();
    bool isV1c[2] = {};
    SteamiBME280* sensor[2] = {};
    const auto body = [&](int i) {
        return [&, i] {
            isV1c[i] = Steami.isV1c();
            sensor[i] = Steami.bme280();
        };
    };
    FakeFibers::run({body(0), body(1)});
    TEST_ASSERT_TRUE(isV1c[0]);
    TEST_ASSERT_TRUE(isV1c[1]);
    TEST_ASSERT_NOT_NULL(sensor[0]);
    TEST_ASSERT_EQUAL_PTR(sensor[0], sensor[1]);
    TEST_ASSERT_EQUAL(alone, framesTo(0x76));
}

// One fiber writes on the bridge while the other needs it for a calibration: both finish.
void test_a_fiber_on_the_bridge_does_not_block_the_board() {
    attachConfig("{\"rev\":131,\"tc\":{\"bme\":{\"g\":1,\"o\":-4.7}}}");
    steamiFakeBme280(steami->i2cInt);
    TEST_ASSERT_TRUE(Steami.begin(SteamiRelease::V1C));
    uint8_t zone[DAPLINK_BRIDGE_CONFIG_SIZE];
    size_t bytes = 0;
    float celsius = NAN;
    FakeFibers::run({[&] { bytes = Steami.daplinkBridge()->readConfig(zone, sizeof(zone)); },
                     [&] {
                         SteamiTemperature temperature;
                         celsius = temperature.read();
                     }});
    TEST_ASSERT_TRUE(bytes > 0);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 25.08f - 4.7f, celsius);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_config_zone_gives_a_v1c_without_a_probe);
    RUN_TEST(test_the_config_zone_gives_a_v1b);
    RUN_TEST(test_without_a_config_zone_the_sensors_tell_the_release);
    RUN_TEST(test_an_old_firmware_gets_no_config_command);
    RUN_TEST(test_a_forced_release_makes_no_traffic);
    RUN_TEST(test_an_unknown_board_says_so);
    RUN_TEST(test_the_climate_comes_from_the_bme280_on_a_v1c);
    RUN_TEST(test_the_same_program_uses_the_wsen_on_a_v1b);
    RUN_TEST(test_the_light_is_not_on_a_v1c);
    RUN_TEST(test_a_silent_chip_is_reported_once);
    RUN_TEST(test_the_calibration_of_the_config_zone_is_applied);
    RUN_TEST(test_the_accelerometer);
    RUN_TEST(test_the_expander_uses_the_pin_of_steami_io);
    RUN_TEST(test_a_v1c_draws_on_the_color_display);
    RUN_TEST(test_a_v1b_draws_on_the_grey_display);
    RUN_TEST(test_the_serial_port_must_be_open);
    RUN_TEST(test_print_info_lists_the_chips);
    RUN_TEST(test_two_fibers_share_the_detection_and_a_chip);
    RUN_TEST(test_a_fiber_on_the_bridge_does_not_block_the_board);
    return UNITY_END();
}
