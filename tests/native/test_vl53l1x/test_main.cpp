// SPDX-License-Identifier: GPL-3.0-or-later

#include <math.h>
#include <unity.h>

#include <map>
#include <vector>

#include "SteamiVL53L1X.h"
#include "Wire.h"
#include "driver_checks.h"
#include "steami_fake_chips.h"

constexpr uint8_t ADDR = VL53L1X_I2C_DEFAULT_ADDR;

static void preloadWhoAmI(bool valid = true) {
    steamiFakeVl53l1xWhoAmI(Wire, valid);
}

static void preloadDataReady(bool ready = true) {
    steamiFakeVl53l1xDataReady(Wire, ready);
}

static void preloadDistance(uint16_t distance) {
    steamiFakeVl53l1xDistance(Wire, distance);
}

SteamiVL53L1X sensor;

void setUp() {
    Wire = TwoWire();
    sensor.begin();
}

void tearDown() {}

void test_begin_detects_device() {
    preloadWhoAmI(true);
    check_begin(sensor);
}

void test_device_id_returns_who_am_i() {
    preloadWhoAmI(true);
    sensor.begin();
    check_who_am_i(sensor, VL53L1X_DEVICE_ID);
}

void test_begin_rejects_wrong_who_am_i() {
    preloadWhoAmI(false);
    TEST_ASSERT_FALSE(sensor.begin());
}

void test_reset_writes_assert_then_release(void) {
    Wire.clearWrites();
    sensor.reset();
    bool sawAssert = false;
    bool sawRelease = false;
    for (const auto& w : Wire.getWrites()) {
        if (w.reg == (uint8_t)REG_SOFT_RESET && w.value == SOFT_RESET_ASSERT) {
            sawAssert = true;
        }
        if (w.reg == (uint8_t)REG_SOFT_RESET && w.value == SOFT_RESET_RELEASE) {
            sawRelease = true;
        }
    }
    TEST_ASSERT_TRUE(sawAssert);
    TEST_ASSERT_TRUE(sawRelease);
}

void test_power_off_writes_assert(void) {
    Wire.clearWrites();
    sensor.powerOff();
    bool sawAssert = false;
    for (const auto& w : Wire.getWrites()) {
        if (w.reg == (uint8_t)REG_SOFT_RESET && w.value == SOFT_RESET_ASSERT) {
            sawAssert = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(sawAssert);
}

void test_power_on_writes_release(void) {
    sensor.powerOn();
    Wire.clearWrites();
    sensor.powerOn();

    bool sawRelease = false;
    for (const auto& w : Wire.getWrites()) {
        if (w.reg == (uint8_t)REG_SOFT_RESET && w.value == SOFT_RESET_RELEASE) {
            sawRelease = true;
        }
    }
    TEST_ASSERT_TRUE(sawRelease);
}

void test_start_ranging_writes_start_value(void) {
    sensor.begin();
    Wire.clearWrites();

    sensor.startRanging();

    bool sawStart = false;
    for (const auto& w : Wire.getWrites()) {
        if (w.reg == (uint8_t)REG_SYSTEM_START && w.value == RANGING_START) {
            sawStart = true;
        }
    }
    TEST_ASSERT_TRUE(sawStart);
}

void test_stop_ranging_writes_stop_value(void) {
    sensor.stopRanging();
    Wire.clearWrites();
    sensor.stopRanging();

    bool sawStop = false;
    for (const auto& w : Wire.getWrites()) {
        if (w.reg == (uint8_t)REG_SYSTEM_START && w.value == RANGING_STOP) {
            sawStop = true;
        }
    }
    TEST_ASSERT_TRUE(sawStop);
}

void test_data_ready_true_when_status_bit_set(void) {
    preloadDataReady(true);
    TEST_ASSERT_TRUE(sensor.dataReady());
}

void test_data_ready_false_when_status_bit_clear(void) {
    preloadDataReady(false);
    TEST_ASSERT_FALSE(sensor.dataReady());
}

void test_data_ready_polarity_inverted(void) {
    sensor.begin();
    Wire.setRegister(ADDR, (uint8_t)REG_GPIO_HV_MUX_CTRL, GPIO_HV_MUX_CTRL_POLARITY);
    Wire.setRegister(ADDR, (uint8_t)REG_GPIO_TIO_HV_STATUS, 0x00);

    TEST_ASSERT_TRUE(sensor.dataReady());
}

void test_distance_mm_returns_correct_value(void) {
    preloadDistance(1234);
    TEST_ASSERT_EQUAL_UINT16(1234, sensor.distanceMm());
}

void test_read_returns_same_as_distance_mm(void) {
    preloadDistance(5678);
    TEST_ASSERT_EQUAL_UINT16(5678, sensor.read());
}

void test_distance_mm_is_plausible(void) {
    preloadDistance(200);
    uint16_t dist = sensor.distanceMm();
    TEST_ASSERT_TRUE(dist > 0 && dist < 4000);
}

void test_valid_measure_gives_range_status_0(void) {
    preloadDistance(1234);
    TEST_ASSERT_EQUAL_UINT16(1234, sensor.distanceMm());
    TEST_ASSERT_EQUAL_UINT8(RANGE_STATUS_VALID, sensor.rangeStatus());
}

void test_failed_measure_returns_0_and_its_range_status(void) {
    preloadDistance(1234);                     // stale distance left in the register
    steamiFakeVl53l1xRawRangeStatus(Wire, 4);  // raw 4: signal failed
    TEST_ASSERT_EQUAL_UINT16(0, sensor.distanceMm());
    TEST_ASSERT_EQUAL_UINT8(2, sensor.rangeStatus());
}

void test_unknown_raw_range_status_gives_255(void) {
    preloadDistance(1234);
    steamiFakeVl53l1xRawRangeStatus(Wire, 0x1F);
    TEST_ASSERT_EQUAL_UINT16(0, sensor.distanceMm());
    TEST_ASSERT_EQUAL_UINT8(RANGE_STATUS_UNKNOWN, sensor.rangeStatus());
}

void test_range_status_unknown_before_any_measure(void) {
    SteamiVL53L1X fresh;
    TEST_ASSERT_EQUAL_UINT8(RANGE_STATUS_UNKNOWN, fresh.rangeStatus());
}

void test_distance_clears_interrupt_after_read(void) {
    preloadDataReady(true);
    sensor.read();
    uint8_t interruptClearVal = Wire.getRegister(ADDR, (uint8_t)REG_SYSTEM_INTERRUPT_CLEAR);
    TEST_ASSERT_EQUAL_UINT8(INTERRUPT_CLEAR, interruptClearVal);
}

// --- setFast() ---

// A VL53L1X that needs time to measure and that can stop answering, which the register map of the
// TwoWire mock cannot do.
class FakeChip : public I2CDevice {
   public:
    struct Frame {
        uint16_t reg;
        std::vector<uint8_t> data;
    };

    std::map<uint16_t, uint8_t> regs;
    std::vector<Frame> frames;  // the writes, one per transaction
    int busyPolls = 0;          // reads of the status register before the measure is ready
    int failAfter = -1;         // transactions accepted before the chip goes silent, -1: no limit

    FakeChip() {
        set(REG_MODEL_ID, {VL53L1X_DEVICE_ID >> 8, VL53L1X_DEVICE_ID & 0xFF});
        set(REG_OSC_CALIBRATE_VAL, {0x00, 40});
        measure(250);
    }

    void set(uint16_t reg, const std::vector<uint8_t>& data) {
        for (uint8_t value : data) {
            regs[reg++] = value;
        }
    }

    void measure(uint16_t mm, uint8_t rawStatus = RANGE_STATUS_RAW_VALID) {
        regs[REG_RESULT_RANGE_STATUS] = rawStatus;
        set(REG_RESULT_RANGE_STATUS + RESULT_DISTANCE_MSB_OFFSET,
            {static_cast<uint8_t>(mm >> 8), static_cast<uint8_t>(mm & 0xFF)});
    }

    int starts() const {
        int count = 0;
        for (const Frame& frame : frames) {
            if (frame.reg == REG_SYSTEM_START && frame.data[0] == RANGING_START) {
                count++;
            }
        }
        return count;
    }

    uint8_t onWrite(const std::vector<uint8_t>& bytes) override {
        if (!answers()) {
            return 2;
        }
        _reg = static_cast<uint16_t>((bytes[0] << 8) | bytes[1]);
        if (bytes.size() > 2) {
            const std::vector<uint8_t> data(bytes.begin() + 2, bytes.end());
            set(_reg, data);
            frames.push_back({_reg, data});
        }
        return 0;
    }

    std::vector<uint8_t> onRead(size_t quantity) override {
        if (!answers()) {
            return {};
        }
        if (_reg == REG_GPIO_TIO_HV_STATUS) {
            const bool ready = busyPolls == 0;
            busyPolls -= ready ? 0 : 1;
            const bool activeLow = (regs[REG_GPIO_HV_MUX_CTRL] & GPIO_HV_MUX_CTRL_POLARITY) != 0;
            return {static_cast<uint8_t>(ready != activeLow ? 1 : 0)};
        }
        std::vector<uint8_t> data;
        for (size_t i = 0; i < quantity; i++) {
            data.push_back(regs[static_cast<uint16_t>(_reg + i)]);
        }
        return data;
    }

   private:
    bool answers() {
        if (failAfter == 0) {
            return false;
        }
        failAfter -= failAfter > 0 ? 1 : 0;
        return true;
    }

    uint16_t _reg = 0;
};

// Starts `sensor` on the chip, and forgets what begin() wrote.
static void beginOn(FakeChip& chip) {
    Wire.attachDevice(ADDR, &chip);
    TEST_ASSERT_TRUE(sensor.begin());
    chip.frames.clear();
}

void test_set_fast_writes_the_settings_of_micropython(void) {
    FakeChip chip;
    beginOn(chip);
    TEST_ASSERT_TRUE(sensor.setFast());

    // The writes of set_continuous(33, mode="short"), in the same order.
    const std::vector<FakeChip::Frame> expected = {
        {0x0087, {0x00}},                                // stop
        {0x0008, {0x09}},                                // end of VL53L1X_SensorInit()
        {0x000B, {0x00}},                                //
        {0x004B, {0x14}},                                // VL53L1X_SetDistanceMode(1)
        {0x0069, {0x38}},                                //
        {0x005E, {0x00, 0xD6, 0x07, 0x00, 0x6E, 0x05}},  // VL53L1X_SetTimingBudgetInMs(33)
        {0x0078, {0x07, 0x05, 0x06, 0x06}},              //
        {0x006C, {0x00, 0x00, 0x06, 0x62}},              // int(40 * 38 * 1.075) = 1634
        {0x0086, {0x01}},                                // forget the previous measure
        {0x0087, {0x40}},                                // start
    };
    TEST_ASSERT_EQUAL_UINT32(expected.size(), chip.frames.size());
    for (size_t i = 0; i < expected.size(); i++) {
        TEST_ASSERT_EQUAL_HEX16(expected[i].reg, chip.frames[i].reg);
        TEST_ASSERT_TRUE(expected[i].data == chip.frames[i].data);
    }
}

void test_set_fast_period_uses_ten_bits_of_the_clock(void) {
    FakeChip chip;
    beginOn(chip);
    chip.set(REG_OSC_CALIBRATE_VAL, {0xFF, 0xFF});
    TEST_ASSERT_TRUE(sensor.setFast());
    // 1023 * 38 * 43 / 40 = 41789
    TEST_ASSERT_EQUAL_HEX8(0x00, chip.regs[0x006C]);
    TEST_ASSERT_EQUAL_HEX8(0x00, chip.regs[0x006D]);
    TEST_ASSERT_EQUAL_HEX8(0xA3, chip.regs[0x006E]);
    TEST_ASSERT_EQUAL_HEX8(0x3D, chip.regs[0x006F]);
}

// A measure in progress ends in spite of the stop: its time is that of the previous settings.
void test_set_continuous_lets_the_previous_measure_end(void) {
    FakeChip chip;
    beginOn(chip);
    uint32_t start = millis();
    TEST_ASSERT_TRUE(sensor.setContinuous(500));
    TEST_ASSERT_EQUAL_UINT32(110, millis() - start);
    start = millis();
    TEST_ASSERT_TRUE(sensor.setFast());
    TEST_ASSERT_EQUAL_UINT32(510, millis() - start);
    beginOn(chip);
    start = millis();
    TEST_ASSERT_TRUE(sensor.setFast());
    TEST_ASSERT_EQUAL_UINT32(110, millis() - start);
}

void test_set_continuous_refuses_wrong_arguments(void) {
    using Mode = SteamiVL53L1X::DistanceMode;
    FakeChip chip;
    beginOn(chip);
    TEST_ASSERT_FALSE(sensor.setContinuous(15, 0, Mode::LONG));
    TEST_ASSERT_FALSE(sensor.setContinuous(34));
    TEST_ASSERT_FALSE(sensor.setContinuous(0));
    TEST_ASSERT_FALSE(sensor.setContinuous(100, 99));
    TEST_ASSERT_FALSE(sensor.setContinuous(100, 1001));
    TEST_ASSERT_EQUAL_UINT32(0, chip.frames.size());
}

void test_set_continuous_writes_the_timeouts_of_each_budget(void) {
    using Mode = SteamiVL53L1X::DistanceMode;
    // _TIMEOUTS of the MicroPython driver, with the VCSEL periods.
    const struct {
        uint16_t budget;
        Mode mode;
        std::vector<uint8_t> data;
    } expected[] = {
        {20, Mode::LONG, {0x00, 0x1E, 0x0F, 0x00, 0x22, 0x0D}},
        {33, Mode::LONG, {0x00, 0x60, 0x0F, 0x00, 0x6E, 0x0D}},
        {50, Mode::LONG, {0x00, 0xAD, 0x0F, 0x00, 0xC6, 0x0D}},
        {100, Mode::LONG, {0x01, 0xCC, 0x0F, 0x01, 0xEA, 0x0D}},
        {200, Mode::LONG, {0x02, 0xD9, 0x0F, 0x02, 0xF8, 0x0D}},
        {500, Mode::LONG, {0x04, 0x8F, 0x0F, 0x04, 0xA4, 0x0D}},
        {15, Mode::SHORT, {0x00, 0x1D, 0x07, 0x00, 0x27, 0x05}},
        {20, Mode::SHORT, {0x00, 0x51, 0x07, 0x00, 0x6E, 0x05}},
        {33, Mode::SHORT, {0x00, 0xD6, 0x07, 0x00, 0x6E, 0x05}},
        {50, Mode::SHORT, {0x01, 0xAE, 0x07, 0x01, 0xE8, 0x05}},
        {100, Mode::SHORT, {0x02, 0xE1, 0x07, 0x03, 0x88, 0x05}},
        {200, Mode::SHORT, {0x03, 0xE1, 0x07, 0x04, 0x96, 0x05}},
        {500, Mode::SHORT, {0x05, 0x91, 0x07, 0x05, 0xC1, 0x05}},
    };
    for (const auto& e : expected) {
        FakeChip chip;
        beginOn(chip);
        TEST_ASSERT_TRUE(sensor.setContinuous(e.budget, 1000, e.mode));
        for (size_t i = 0; i < e.data.size(); i++) {
            TEST_ASSERT_EQUAL_HEX8(e.data[i], chip.regs[REG_RANGE_TIMEOUT_A + i]);
        }
    }
}

void test_distance_tells_a_timeout_from_a_doubtful_measure(void) {
    FakeChip chip;
    beginOn(chip);
    uint16_t distance = 1;
    chip.measure(1234, 4);  // signal failed
    TEST_ASSERT_TRUE(sensor.distanceMm(distance));
    TEST_ASSERT_EQUAL_UINT16(0, distance);
    chip.measure(1234);
    TEST_ASSERT_TRUE(sensor.distanceMm(distance));
    TEST_ASSERT_EQUAL_UINT16(1234, distance);
    chip.busyPolls = 1000000;
    TEST_ASSERT_FALSE(sensor.distanceMm(distance));
    TEST_ASSERT_EQUAL_UINT16(0, distance);
}

void test_default_read_that_waits_starts_a_new_measure(void) {
    FakeChip chip;
    beginOn(chip);
    chip.busyPolls = 3;
    TEST_ASSERT_EQUAL_UINT16(250, sensor.read());
    TEST_ASSERT_EQUAL_INT(1, chip.starts());
}

void test_fast_read_waits_without_a_new_start(void) {
    FakeChip chip;
    beginOn(chip);
    TEST_ASSERT_TRUE(sensor.setFast());
    chip.frames.clear();
    for (int i = 0; i < 3; i++) {
        chip.busyPolls = 30;
        TEST_ASSERT_EQUAL_UINT16(250, sensor.read());
    }
    TEST_ASSERT_EQUAL_UINT32(3, chip.frames.size());  // the interrupt cleared after each measure
    TEST_ASSERT_EQUAL_INT(0, chip.starts());
}

void test_fast_read_with_inverted_polarity(void) {
    FakeChip chip;
    beginOn(chip);
    TEST_ASSERT_TRUE(sensor.setFast());
    chip.regs[REG_GPIO_HV_MUX_CTRL] = GPIO_HV_MUX_CTRL_POLARITY;
    chip.busyPolls = 30;
    const uint32_t start = millis();
    TEST_ASSERT_EQUAL_UINT16(250, sensor.read());
    TEST_ASSERT_EQUAL_UINT32(30, millis() - start);
}

void test_fast_read_refuses_doubtful_measures(void) {
    FakeChip chip;
    beginOn(chip);
    TEST_ASSERT_TRUE(sensor.setFast());
    for (uint8_t raw = 0; raw <= RANGE_STATUS_MASK; raw++) {
        chip.measure(1234, raw);
        const bool valid = raw == RANGE_STATUS_RAW_VALID;
        TEST_ASSERT_EQUAL_UINT16(valid ? 1234 : 0, sensor.read());
        TEST_ASSERT_EQUAL(valid, sensor.rangeStatus() == RANGE_STATUS_VALID);
    }
}

void test_fast_read_times_out_when_the_sensor_stops_measuring(void) {
    FakeChip chip;
    beginOn(chip);
    TEST_ASSERT_TRUE(sensor.setFast());
    chip.busyPolls = 1000000;
    const uint32_t start = millis();
    TEST_ASSERT_EQUAL_UINT16(0, sensor.read());
    TEST_ASSERT_EQUAL_UINT8(RANGE_STATUS_UNKNOWN, sensor.rangeStatus());
    TEST_ASSERT_UINT32_WITHIN(10, 2000, millis() - start);
}

void test_fast_read_returns_at_once_when_the_sensor_is_silent(void) {
    FakeChip chip;
    beginOn(chip);
    TEST_ASSERT_TRUE(sensor.setFast());
    chip.failAfter = 0;
    const uint32_t start = millis();
    TEST_ASSERT_EQUAL_UINT16(0, sensor.read());
    TEST_ASSERT_EQUAL_UINT8(RANGE_STATUS_UNKNOWN, sensor.rangeStatus());
    TEST_ASSERT_EQUAL_UINT32(0, millis() - start);
}

void test_set_fast_fails_when_any_transaction_fails(void) {
    // Ten writes, and two transactions to read the clock.
    for (int accepted = 0; accepted < 12; accepted++) {
        FakeChip chip;
        beginOn(chip);
        chip.failAfter = accepted;
        TEST_ASSERT_FALSE(sensor.setFast());

        // The default behaviour is kept: a read that waits starts the sensor.
        chip.failAfter = -1;
        chip.frames.clear();
        chip.busyPolls = 3;
        TEST_ASSERT_EQUAL_UINT16(250, sensor.read());
        TEST_ASSERT_EQUAL_INT(1, chip.starts());
        TEST_ASSERT_TRUE(sensor.setFast());
    }
}

void test_begin_goes_back_to_the_default_settings(void) {
    FakeChip chip;
    beginOn(chip);
    const std::map<uint16_t, uint8_t> defaults = chip.regs;
    TEST_ASSERT_TRUE(sensor.setFast());
    beginOn(chip);
    for (uint16_t reg = REG_DEFAULT_CONFIG_START; reg <= REG_SYSTEM_START; reg++) {
        TEST_ASSERT_EQUAL_HEX8(defaults.at(reg), chip.regs[reg]);
    }
    for (int i = 0; i < 2; i++) {
        chip.busyPolls = 3;
        sensor.read();
    }
    TEST_ASSERT_EQUAL_INT(2, chip.starts());
}

void test_fast_read_after_stop_starts_the_sensor_once(void) {
    FakeChip chip;
    beginOn(chip);
    TEST_ASSERT_TRUE(sensor.setFast());
    sensor.stopRanging();
    chip.frames.clear();
    for (int i = 0; i < 2; i++) {
        chip.busyPolls = 3;
        sensor.read();
    }
    TEST_ASSERT_EQUAL_INT(1, chip.starts());
}

void test_reset_and_power_off_forget_set_fast(void) {
    void (*const forget[])() = {[] { sensor.reset(); }, [] { sensor.powerOff(); }};
    for (auto action : forget) {
        FakeChip chip;
        beginOn(chip);
        TEST_ASSERT_TRUE(sensor.setFast());
        action();
        chip.frames.clear();
        for (int i = 0; i < 2; i++) {
            chip.busyPolls = 3;
            sensor.read();
        }
        TEST_ASSERT_EQUAL_INT(2, chip.starts());
    }
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_begin_detects_device);
    RUN_TEST(test_begin_rejects_wrong_who_am_i);
    RUN_TEST(test_device_id_returns_who_am_i);
    RUN_TEST(test_reset_writes_assert_then_release);
    RUN_TEST(test_power_off_writes_assert);
    RUN_TEST(test_power_on_writes_release);
    RUN_TEST(test_start_ranging_writes_start_value);
    RUN_TEST(test_stop_ranging_writes_stop_value);
    RUN_TEST(test_data_ready_true_when_status_bit_set);
    RUN_TEST(test_data_ready_false_when_status_bit_clear);
    RUN_TEST(test_data_ready_polarity_inverted);
    RUN_TEST(test_distance_mm_returns_correct_value);
    RUN_TEST(test_read_returns_same_as_distance_mm);
    RUN_TEST(test_distance_mm_is_plausible);
    RUN_TEST(test_distance_clears_interrupt_after_read);
    RUN_TEST(test_valid_measure_gives_range_status_0);
    RUN_TEST(test_failed_measure_returns_0_and_its_range_status);
    RUN_TEST(test_unknown_raw_range_status_gives_255);
    RUN_TEST(test_range_status_unknown_before_any_measure);
    RUN_TEST(test_set_fast_writes_the_settings_of_micropython);
    RUN_TEST(test_set_fast_period_uses_ten_bits_of_the_clock);
    RUN_TEST(test_set_continuous_lets_the_previous_measure_end);
    RUN_TEST(test_set_continuous_refuses_wrong_arguments);
    RUN_TEST(test_set_continuous_writes_the_timeouts_of_each_budget);
    RUN_TEST(test_distance_tells_a_timeout_from_a_doubtful_measure);
    RUN_TEST(test_default_read_that_waits_starts_a_new_measure);
    RUN_TEST(test_fast_read_waits_without_a_new_start);
    RUN_TEST(test_fast_read_with_inverted_polarity);
    RUN_TEST(test_fast_read_refuses_doubtful_measures);
    RUN_TEST(test_fast_read_times_out_when_the_sensor_stops_measuring);
    RUN_TEST(test_fast_read_returns_at_once_when_the_sensor_is_silent);
    RUN_TEST(test_set_fast_fails_when_any_transaction_fails);
    RUN_TEST(test_begin_goes_back_to_the_default_settings);
    RUN_TEST(test_fast_read_after_stop_starts_the_sensor_once);
    RUN_TEST(test_reset_and_power_off_forget_set_fast);
    return UNITY_END();
}
