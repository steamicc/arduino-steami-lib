// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include <vector>

#include "BusFailures.h"
#include "SteamiWsenPads.h"
#include "SteamiWsenPads_const.h"
#include "Wire.h"
#include "driver_checks.h"
#include "steami_fake_chips.h"

constexpr uint8_t ADDR = WSEN_PADS_I2C_DEFAULT_ADDR;

static void preloadDeviceId(bool valid = true) {
    steamiFakeWsenPadsId(Wire, valid);
}

// Force the device to look "powered on" so reads don't auto-trigger a
// one-shot. Tests that exercise the auto-trigger path explicitly clear
// CTRL_1 first.
static void preloadPoweredOn() {
    Wire.setRegister(ADDR, REG_CTRL_1, CTRL1_BDU | (ODR_1_HZ << CTRL1_ODR_SHIFT));
}

static void preloadMeasurement(float tempC, float pressureHpa) {
    steamiFakeWsenPadsMeasurement(Wire, tempC, pressureHpa);
}

SteamiWsenPads sensor;

void setUp() {
    Wire = TwoWire();
    preloadDeviceId();
    sensor = SteamiWsenPads();
}

void tearDown(void) {}

void test_begin_detects_device(void) {
    check_begin(sensor);
}

void test_begin_rejects_wrong_device_id(void) {
    preloadDeviceId(false);
    TEST_ASSERT_FALSE(sensor.begin());
}

void test_device_id_returns_correct_value(void) {
    check_who_am_i(sensor, WSEN_PADS_DEVICE_ID);
}

void test_power_on_sets_ctrl1(void) {
    sensor.begin();
    sensor.powerOn();
    uint8_t ctrl1 = Wire.getRegister(ADDR, REG_CTRL_1);
    TEST_ASSERT_BITS_HIGH(CTRL1_BDU, ctrl1);
    TEST_ASSERT_NOT_EQUAL(0, ctrl1 & CTRL1_ODR_MASK);
}

void test_power_off_clears_ctrl1_odr(void) {
    sensor.begin();
    sensor.powerOn();
    sensor.powerOff();
    uint8_t ctrl1 = Wire.getRegister(ADDR, REG_CTRL_1);
    TEST_ASSERT_EQUAL(0, ctrl1 & CTRL1_ODR_MASK);
}

void test_set_continuous_writes_expected_ctrl1(void) {
    sensor.begin();
    sensor.setContinuous(ODR_1_HZ);
    uint8_t ctrl1 = Wire.getRegister(ADDR, REG_CTRL_1);
    uint8_t expected = CTRL1_BDU | (ODR_1_HZ << CTRL1_ODR_SHIFT);
    TEST_ASSERT_EQUAL_HEX8(expected, ctrl1);
}

void test_low_noise_changes_in_power_down_and_keeps_the_rate(void) {
    sensor.begin();
    TEST_ASSERT_TRUE(sensor.setContinuous(ODR_25_HZ, false, true));
    const uint8_t ctrl1 = Wire.getRegister(ADDR, REG_CTRL_1);
    Wire.clearWrites();
    TEST_ASSERT_TRUE(sensor.enableLowNoise());
    const auto& writes = Wire.getWrites();
    TEST_ASSERT_EQUAL_UINT32(3, writes.size());
    TEST_ASSERT_EQUAL_HEX8(REG_CTRL_1, writes[0].reg);
    TEST_ASSERT_EQUAL_HEX8(0, writes[0].value & CTRL1_ODR_MASK);
    TEST_ASSERT_EQUAL_HEX8(REG_CTRL_2, writes[1].reg);
    TEST_ASSERT_BITS_HIGH(CTRL2_LOW_NOISE_EN, writes[1].value);
    TEST_ASSERT_EQUAL_HEX8(ctrl1, Wire.getRegister(ADDR, REG_CTRL_1));

    TEST_ASSERT_TRUE(sensor.disableLowNoise());
    TEST_ASSERT_BITS_LOW(CTRL2_LOW_NOISE_EN, Wire.getRegister(ADDR, REG_CTRL_2));
    TEST_ASSERT_EQUAL_HEX8(ctrl1, Wire.getRegister(ADDR, REG_CTRL_1));
}

void test_low_noise_is_refused_at_100_and_200_hz(void) {
    sensor.begin();
    for (uint8_t odr : {ODR_100_HZ, ODR_200_HZ}) {
        TEST_ASSERT_TRUE(sensor.setContinuous(odr));
        TEST_ASSERT_FALSE(sensor.enableLowNoise());
        TEST_ASSERT_FALSE(sensor.setContinuous(odr, true));
        TEST_ASSERT_BITS_LOW(CTRL2_LOW_NOISE_EN, Wire.getRegister(ADDR, REG_CTRL_2));
        TEST_ASSERT_EQUAL_HEX8(CTRL1_BDU | (odr << CTRL1_ODR_SHIFT),
                               Wire.getRegister(ADDR, REG_CTRL_1));
    }
}

void test_a_read_in_power_down_keeps_the_low_noise(void) {
    sensor.begin();
    TEST_ASSERT_TRUE(sensor.enableLowNoise());
    preloadMeasurement(23.0f, 1013.0f);
    sensor.read();
    TEST_ASSERT_BITS_HIGH(CTRL2_LOW_NOISE_EN, Wire.getRegister(ADDR, REG_CTRL_2));
}

void test_trigger_one_shot_sets_ctrl2_one_shot(void) {
    sensor.begin();
    sensor.triggerOneShot();
    uint8_t ctrl2 = Wire.getRegister(ADDR, REG_CTRL_2);
    TEST_ASSERT_BITS_HIGH(CTRL2_ONE_SHOT, ctrl2);
}

void test_trigger_one_shot_powers_down_first(void) {
    // ONE_SHOT only fires from ODR=000. Verify the trigger forces the
    // power-down before flipping the bit.
    sensor.begin();
    sensor.setContinuous(ODR_25_HZ);
    sensor.triggerOneShot();
    uint8_t ctrl1 = Wire.getRegister(ADDR, REG_CTRL_1);
    TEST_ASSERT_EQUAL(0, ctrl1 & CTRL1_ODR_MASK);
}

void test_data_ready_reflects_status_register(void) {
    sensor.begin();
    Wire.setRegister(ADDR, REG_STATUS, 0);
    TEST_ASSERT_FALSE(sensor.dataReady());
    TEST_ASSERT_FALSE(sensor.pressureReady());
    TEST_ASSERT_FALSE(sensor.temperatureReady());

    Wire.setRegister(ADDR, REG_STATUS, STATUS_P_DA);
    TEST_ASSERT_FALSE(sensor.dataReady());
    TEST_ASSERT_TRUE(sensor.pressureReady());
    TEST_ASSERT_FALSE(sensor.temperatureReady());

    Wire.setRegister(ADDR, REG_STATUS, STATUS_P_DA | STATUS_T_DA);
    TEST_ASSERT_TRUE(sensor.dataReady());
    TEST_ASSERT_TRUE(sensor.pressureReady());
    TEST_ASSERT_TRUE(sensor.temperatureReady());
}

void test_read_returns_converted_values(void) {
    sensor.begin();
    sensor.setContinuous(ODR_1_HZ);
    preloadMeasurement(23.0f, 1013.0f);

    auto r = sensor.read();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 23.0f, r.temperature);
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 1013.0f, r.pressure);
}

void test_pressure_hpa_returns_nan_on_powered_down_timeout(void) {
    // begin() leaves the part in power-down. With STATUS reporting no
    // data ready, the auto-trigger path times out and pressureHpa()
    // must surface NaN — not silently return 0 hPa.
    sensor.begin();
    Wire.setRegister(ADDR, REG_STATUS, 0);
    TEST_ASSERT_TRUE(isnan(sensor.pressureHpa()));
}

// pressure_pa() / pressure_kpa() of the MicroPython driver (#316).
void test_pressure_pa_and_kpa_scale_the_hpa_reading(void) {
    sensor.begin();
    sensor.setContinuous(ODR_1_HZ);
    preloadMeasurement(23.0f, 1013.25f);

    TEST_ASSERT_FLOAT_WITHIN(10.0f, 101325.0f, sensor.pressurePa());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 101.325f, sensor.pressureKpa());
}

void test_pressure_pa_and_kpa_return_nan_on_powered_down_timeout(void) {
    sensor.begin();
    Wire.setRegister(ADDR, REG_STATUS, 0);
    TEST_ASSERT_TRUE(isnan(sensor.pressurePa()));
    TEST_ASSERT_TRUE(isnan(sensor.pressureKpa()));
}

void test_temperature_returns_nan_on_powered_down_timeout(void) {
    sensor.begin();
    Wire.setRegister(ADDR, REG_STATUS, 0);
    TEST_ASSERT_TRUE(isnan(sensor.temperature()));
}

void test_set_temperature_offset_shifts_reading(void) {
    sensor.begin();
    sensor.setContinuous(ODR_1_HZ);
    preloadMeasurement(23.0f, 1013.0f);
    sensor.setTemperatureOffset(1.5f);

    TEST_ASSERT_FLOAT_WITHIN(0.01f, 24.5f, sensor.temperature());
}

void test_calibrate_temperature_applies_correction(void) {
    sensor.begin();
    sensor.setContinuous(ODR_1_HZ);
    sensor.calibrateTemperature(1.0f, 0.0f, 22.0f, 20.0f);
    preloadMeasurement(20.0f, 1013.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 22.0f, sensor.temperature());
}

void test_calibrate_temperature_returns_true(void) {
    sensor.begin();
    TEST_ASSERT_TRUE(sensor.calibrateTemperature(1.0f, 0.0f, 22.0f, 20.0f));
}

void test_calibrate_temperature_with_equal_points_keeps_calibration(void) {
    // Same contract as ISM330DL, LIS2MDL and MicroPython (ValueError there).
    // Start from a gain != 1 so that a reset of the gain alone would show.
    sensor.begin();
    sensor.setContinuous(ODR_1_HZ);
    sensor.calibrateTemperature(1.0f, 0.0f, 22.0f, 20.0f);  // gain 1.05, offset 1.0
    TEST_ASSERT_FALSE(sensor.calibrateTemperature(0.0f, 5.0f, 100.0f, 5.0f));
    preloadMeasurement(20.0f, 1013.0f);

    // 1.05 * 20 + 1.0 = 22.0 (gain reset to 1: 21.0, identity: 20.0)
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 22.0f, sensor.temperature());
}

void test_set_temperature_offset_replaces_two_point_calibration(void) {
    // One calibration at a time, as in MicroPython: the offset resets the
    // gain to 1 and calibrateTemperature() replaces the offset.
    sensor.begin();
    sensor.setContinuous(ODR_1_HZ);
    sensor.calibrateTemperature(1.0f, 0.0f, 22.0f, 20.0f);  // gain 1.05, offset 1.0
    sensor.setTemperatureOffset(0.5f);
    preloadMeasurement(20.0f, 1013.0f);

    // 1.0 * 20 + 0.5 = 20.5 (it was 22.5 when the offset stacked)
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 20.5f, sensor.temperature());
}

void test_calibrate_temperature_replaces_offset(void) {
    sensor.begin();
    sensor.setContinuous(ODR_1_HZ);
    sensor.setTemperatureOffset(0.5f);
    sensor.calibrateTemperature(1.0f, 0.0f, 22.0f, 20.0f);
    preloadMeasurement(20.0f, 1013.0f);

    TEST_ASSERT_FLOAT_WITHIN(0.01f, 22.0f, sensor.temperature());
}

void test_read_applies_the_same_calibration(void) {
    sensor.begin();
    sensor.setContinuous(ODR_1_HZ);
    sensor.calibrateTemperature(1.0f, 0.0f, 22.0f, 20.0f);
    sensor.setTemperatureOffset(0.5f);
    preloadMeasurement(20.0f, 1013.0f);

    TEST_ASSERT_FLOAT_WITHIN(0.01f, 20.5f, sensor.read().temperature);
}

void test_reboot_writes_ctrl2_boot(void) {
    sensor.begin();
    Wire.clearWrites();
    Wire.setRegister(ADDR, REG_CTRL_2, 0);
    sensor.reboot();
    bool sawBootSet = false;
    for (const auto& w : Wire.getWrites()) {
        if (w.reg == REG_CTRL_2 && (w.value & CTRL2_BOOT)) {
            sawBootSet = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(sawBootSet);
}

// --- One-shot with a sample left unread (#571) ---

// Register model of the chip. The register map of the Wire mock cannot show a
// sample left unread: here P_DA and T_DA stay set until the outputs are read
// (to confirm on the chip), and a conversion ends some time after ONE_SHOT.
class FakePads : public I2CDevice {
   public:
    static constexpr uint32_t CONVERSION_MS = 5;
    static constexpr float OLD_HPA = 900.0f;
    static constexpr float OLD_C = 10.0f;
    static constexpr float NEW_HPA = 1013.25f;
    static constexpr float NEW_C = 25.0f;

    bool converts = true;  // false: a one-shot never ends

    FakePads() { regs_[REG_DEVICE_ID] = WSEN_PADS_DEVICE_ID; }

    uint8_t reg(uint8_t address) const { return regs_[address]; }

    // End of a conversion: new outputs, ready bits set.
    void store(float pressureHpa, float tempC) {
        const int32_t p = static_cast<int32_t>(lroundf(pressureHpa * 4096.0f));
        const int32_t t = static_cast<int32_t>(lroundf(tempC * 100.0f));
        regs_[REG_DATA_P_XL] = p & 0xFF;
        regs_[REG_DATA_P_L] = (p >> 8) & 0xFF;
        regs_[REG_DATA_P_H] = (p >> 16) & 0xFF;
        regs_[REG_DATA_T_L] = t & 0xFF;
        regs_[REG_DATA_T_H] = (t >> 8) & 0xFF;
        regs_[REG_STATUS] = STATUS_P_DA | STATUS_T_DA;
    }

    uint8_t onWrite(const std::vector<uint8_t>& frame) override {
        if (frame.empty()) {
            return 0;
        }
        pointer_ = frame[0];
        for (size_t i = 1; i < frame.size(); ++i) {
            uint8_t value = frame[i];
            if (pointer_ == REG_CTRL_2 && (value & CTRL2_ONE_SHOT)) {
                // Only effective in power-down; the bit clears itself.
                if ((regs_[REG_CTRL_1] & CTRL1_ODR_MASK) == 0) {
                    converting_ = true;
                    start_ = millis();
                }
                value &= static_cast<uint8_t>(~CTRL2_ONE_SHOT);
            }
            regs_[pointer_++] = value;
        }
        return 0;
    }

    std::vector<uint8_t> onRead(size_t quantity) override {
        if (converting_ && converts && millis() - start_ >= CONVERSION_MS) {
            converting_ = false;
            store(NEW_HPA, NEW_C);
        }
        std::vector<uint8_t> data;
        for (size_t i = 0; i < quantity; ++i) {
            data.push_back(regs_[pointer_]);
            // Reading the last byte of an output clears its ready bit.
            if (pointer_ == REG_DATA_P_H) {
                regs_[REG_STATUS] &= static_cast<uint8_t>(~STATUS_P_DA);
            } else if (pointer_ == REG_DATA_T_H) {
                regs_[REG_STATUS] &= static_cast<uint8_t>(~STATUS_T_DA);
            }
            ++pointer_;
        }
        return data;
    }

   private:
    uint8_t regs_[256] = {};
    uint8_t pointer_ = 0;
    bool converting_ = false;
    uint32_t start_ = 0;
};

// Sensor in power-down, with a sample left unread.
static void beginWithUnreadSample(FakePads& chip) {
    Wire.attachDevice(ADDR, &chip);
    TEST_ASSERT_TRUE(sensor.begin());
    chip.store(FakePads::OLD_HPA, FakePads::OLD_C);
}

static void assertNewSample(const SteamiWsenPads::ReadResult& r) {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, FakePads::NEW_HPA, r.pressure);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, FakePads::NEW_C, r.temperature);
}

void test_read_one_shot_drops_an_unread_sample(void) {
    FakePads chip;
    beginWithUnreadSample(chip);
    assertNewSample(sensor.readOneShot());
}

void test_read_one_shot_drops_the_last_continuous_sample(void) {
    FakePads chip;
    Wire.attachDevice(ADDR, &chip);
    TEST_ASSERT_TRUE(sensor.begin());
    sensor.setContinuous(ODR_10_HZ);
    chip.store(FakePads::OLD_HPA, FakePads::OLD_C);
    assertNewSample(sensor.readOneShot());
    TEST_ASSERT_EQUAL(0, chip.reg(REG_CTRL_1) & CTRL1_ODR_MASK);
}

void test_read_drops_an_unread_sample_when_powered_down(void) {
    FakePads chip;
    beginWithUnreadSample(chip);
    assertNewSample(sensor.read());
}

// pressureRaw() and temperatureRaw() are private: seen through their callers.
void test_pressure_drops_an_unread_sample_when_powered_down(void) {
    FakePads chip;
    beginWithUnreadSample(chip);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, FakePads::NEW_HPA, sensor.pressureHpa());
}

void test_temperature_drops_an_unread_sample_when_powered_down(void) {
    FakePads chip;
    beginWithUnreadSample(chip);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, FakePads::NEW_C, sensor.temperature());
}

void test_one_shot_reads_time_out_despite_an_unread_sample(void) {
    FakePads chip;
    chip.converts = false;
    beginWithUnreadSample(chip);
    SteamiWsenPads::ReadResult r = sensor.readOneShot();
    TEST_ASSERT_TRUE(isnan(r.pressure));
    TEST_ASSERT_TRUE(isnan(r.temperature));

    chip.store(FakePads::OLD_HPA, FakePads::OLD_C);
    r = sensor.read();
    TEST_ASSERT_TRUE(isnan(r.pressure));
    TEST_ASSERT_TRUE(isnan(r.temperature));

    chip.store(FakePads::OLD_HPA, FakePads::OLD_C);
    TEST_ASSERT_TRUE(isnan(sensor.pressureHpa()));

    chip.store(FakePads::OLD_HPA, FakePads::OLD_C);
    TEST_ASSERT_TRUE(isnan(sensor.temperature()));
}

void test_trigger_one_shot_is_not_ready_before_the_conversion_ends(void) {
    FakePads chip;
    beginWithUnreadSample(chip);
    const uint32_t start = millis();
    sensor.triggerOneShot();
    TEST_ASSERT_EQUAL_UINT32(start, millis());  // non-blocking
    TEST_ASSERT_FALSE(sensor.dataReady());
    delay(FakePads::CONVERSION_MS);
    TEST_ASSERT_TRUE(sensor.dataReady());
}

// ---- I2C errors ----

// The chip answers, except when the driver reads from `broken`.
class BrokenRegister : public I2CDevice {
   public:
    std::map<uint8_t, uint8_t> regs;
    int broken = -1;

    uint8_t onWrite(const std::vector<uint8_t>& frame) override {
        if (!frame.empty()) {
            _current = frame[0];
        }
        for (size_t i = 1; i < frame.size(); i++) {
            regs[static_cast<uint8_t>(_current + i - 1)] = frame[i];
        }
        return 0;
    }
    std::vector<uint8_t> onRead(size_t quantity) override {
        std::vector<uint8_t> data;
        for (size_t i = 0; i < quantity && _current != broken; i++) {
            data.push_back(regs[static_cast<uint8_t>(_current + i)]);
        }
        return data;
    }

   private:
    uint8_t _current = 0;
};

void test_a_failed_read_of_the_outputs_gives_nan(void) {
    for (uint8_t reg : {REG_DATA_P_XL, REG_DATA_T_L}) {
        BrokenRegister broken;
        broken.regs[REG_DEVICE_ID] = WSEN_PADS_DEVICE_ID;
        Wire.attachDevice(WSEN_PADS_I2C_DEFAULT_ADDR, &broken);
        TEST_ASSERT_TRUE(sensor.begin());
        sensor.setContinuous(ODR_1_HZ);
        TEST_ASSERT_FALSE(isnan(sensor.read().pressure));

        broken.broken = reg;
        auto r = sensor.read();
        TEST_ASSERT_TRUE(isnan(r.pressure));
        TEST_ASSERT_TRUE(isnan(r.temperature));
        TEST_ASSERT_EQUAL(reg == REG_DATA_P_XL, isnan(sensor.pressureHpa()));
        TEST_ASSERT_EQUAL(reg == REG_DATA_T_L, isnan(sensor.temperature()));
    }
}

// --- One failed read, then the bus works again: the settings must survive.

static void checkFailures(void (*action)()) {
    checkRegistersSurvive(
        ADDR, {REG_CTRL_1, REG_CTRL_2},
        [] {
            setUp();
            sensor.begin();
            sensor.setContinuous(ODR_25_HZ);
            sensor.enableLowPass(true);
            sensor.enableLowNoise();
            preloadMeasurement(21.0f, 1013.0f);
            Wire.setRegister(ADDR, REG_STATUS, STATUS_P_DA | STATUS_T_DA);
        },
        action);
}

void test_a_failed_read_keeps_the_settings(void) {
    checkFailures([] { sensor.powerOff(); });
    checkFailures([] { sensor.enableLowPass(false); });
    checkFailures([] { sensor.disableLowPass(); });
    checkFailures([] { sensor.disableLowNoise(); });
    checkFailures([] { sensor.triggerOneShot(true); });
}

// A failed read of CTRL_1 reads as "power-down": the continuous mode must not be stopped.
void test_a_failed_read_keeps_the_continuous_mode(void) {
    checkFailures([] { sensor.read(); });
    checkFailures([] { sensor.pressureHpa(); });
    checkFailures([] { sensor.temperature(); });
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_begin_detects_device);
    RUN_TEST(test_begin_rejects_wrong_device_id);
    RUN_TEST(test_device_id_returns_correct_value);
    RUN_TEST(test_power_on_sets_ctrl1);
    RUN_TEST(test_power_off_clears_ctrl1_odr);
    RUN_TEST(test_set_continuous_writes_expected_ctrl1);
    RUN_TEST(test_low_noise_changes_in_power_down_and_keeps_the_rate);
    RUN_TEST(test_low_noise_is_refused_at_100_and_200_hz);
    RUN_TEST(test_a_read_in_power_down_keeps_the_low_noise);
    RUN_TEST(test_trigger_one_shot_sets_ctrl2_one_shot);
    RUN_TEST(test_trigger_one_shot_powers_down_first);
    RUN_TEST(test_data_ready_reflects_status_register);
    RUN_TEST(test_read_returns_converted_values);
    RUN_TEST(test_pressure_hpa_returns_nan_on_powered_down_timeout);
    RUN_TEST(test_pressure_pa_and_kpa_scale_the_hpa_reading);
    RUN_TEST(test_pressure_pa_and_kpa_return_nan_on_powered_down_timeout);
    RUN_TEST(test_temperature_returns_nan_on_powered_down_timeout);
    RUN_TEST(test_set_temperature_offset_shifts_reading);
    RUN_TEST(test_calibrate_temperature_applies_correction);
    RUN_TEST(test_calibrate_temperature_returns_true);
    RUN_TEST(test_calibrate_temperature_with_equal_points_keeps_calibration);
    RUN_TEST(test_set_temperature_offset_replaces_two_point_calibration);
    RUN_TEST(test_calibrate_temperature_replaces_offset);
    RUN_TEST(test_read_applies_the_same_calibration);
    RUN_TEST(test_reboot_writes_ctrl2_boot);
    RUN_TEST(test_read_one_shot_drops_an_unread_sample);
    RUN_TEST(test_read_one_shot_drops_the_last_continuous_sample);
    RUN_TEST(test_read_drops_an_unread_sample_when_powered_down);
    RUN_TEST(test_pressure_drops_an_unread_sample_when_powered_down);
    RUN_TEST(test_temperature_drops_an_unread_sample_when_powered_down);
    RUN_TEST(test_one_shot_reads_time_out_despite_an_unread_sample);
    RUN_TEST(test_trigger_one_shot_is_not_ready_before_the_conversion_ends);
    RUN_TEST(test_a_failed_read_of_the_outputs_gives_nan);
    RUN_TEST(test_a_failed_read_keeps_the_settings);
    RUN_TEST(test_a_failed_read_keeps_the_continuous_mode);
    return UNITY_END();
}
