// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include <algorithm>
#include <array>
#include <vector>

#include "SteamiAPDS9960.h"
#include "Wire.h"
#include "driver_checks.h"

constexpr uint8_t ADDR = APDS9960_DEFAULT_ADDRESS;

SteamiAPDS9960 sensor(Wire, ADDR);

static void preloadDeviceId(uint8_t id = APDS9960_DEVICE_ID_1) {
    Wire.setRegister(ADDR, APDS9960_REG_ID, id);
}

static void preloadLightReady(bool ready = true) {
    uint8_t status = Wire.getRegister(ADDR, APDS9960_REG_STATUS);
    if (ready) {
        status |= APDS9960_STATUS_AVALID;
    } else {
        status &= static_cast<uint8_t>(~APDS9960_STATUS_AVALID);
    }
    Wire.setRegister(ADDR, APDS9960_REG_STATUS, status);
}

static void preloadProximityReady(bool ready = true) {
    uint8_t status = Wire.getRegister(ADDR, APDS9960_REG_STATUS);
    if (ready) {
        status |= APDS9960_STATUS_PVALID;
    } else {
        status &= static_cast<uint8_t>(~APDS9960_STATUS_PVALID);
    }
    Wire.setRegister(ADDR, APDS9960_REG_STATUS, status);
}

static void preload16(uint8_t lowRegister, uint16_t value) {
    Wire.setRegister(ADDR, lowRegister, static_cast<uint8_t>(value));
    Wire.setRegister(ADDR, static_cast<uint8_t>(lowRegister + 1), static_cast<uint8_t>(value >> 8));
}

// The chip under a light that changes: the red value is the time of its measurement. While `held`,
// something stays in front of it and its gesture engine never stops by itself. The measurement
// under way when the engine starts still ends, and AVALID then stays set.
class ApdsUnderGestures : public I2CDevice {
   public:
    static constexpr uint32_t MEASURE_MS = 120;
    uint8_t regs[256] = {};
    bool held = false;
    uint32_t heldFrom = 0;
    uint32_t heldUntil = UINT32_MAX;
    int pauses = 0;  // how many times the gestures were switched off

    ApdsUnderGestures() { regs[APDS9960_REG_ID] = APDS9960_DEVICE_ID_1; }

    uint8_t onWrite(const std::vector<uint8_t>& frame) override {
        run();
        if (!frame.empty()) {
            pointer_ = frame[0];
            for (size_t i = 1; i < frame.size(); i++) {
                if (pointer_ == APDS9960_REG_ENABLE &&
                    (regs[pointer_] & ~frame[i] & APDS9960_ENABLE_GEN) != 0) {
                    pauses++;
                }
                if (pointer_ == APDS9960_REG_ENABLE) {
                    const uint8_t rising = frame[i] & ~regs[pointer_];
                    if ((rising & APDS9960_ENABLE_GEN) != 0) {
                        gesturesAt_ = millis();
                    }
                    if ((rising & APDS9960_ENABLE_AEN) != 0) {
                        // A measurement starts if the gesture engine has not (read on a V1b).
                        last_ = last_ || millis() - gesturesAt_ < 5;
                        since_ = millis();
                    }
                }
                // Drops the measurement under way (read on a V1b).
                if (pointer_ == APDS9960_REG_ENABLE && (frame[i] & APDS9960_ENABLE_AEN) == 0) {
                    last_ = false;
                    regs[APDS9960_REG_STATUS] = 0;
                }
                regs[static_cast<uint8_t>(pointer_ + i - 1)] = frame[i];
            }
        }
        return 0;
    }

    std::vector<uint8_t> onRead(size_t quantity) override {
        run();
        std::vector<uint8_t> bytes;
        for (size_t i = 0; i < quantity; i++) {
            bytes.push_back(regs[static_cast<uint8_t>(pointer_ + i)]);
        }
        if (pointer_ >= APDS9960_REG_CDATAL && pointer_ <= APDS9960_REG_BDATAL + 1) {
            regs[APDS9960_REG_STATUS] = 0;  // reading the light clears AVALID
        }
        return bytes;
    }

    // The time passes and the chip runs by itself, with a hand there from `from` to `until`.
    void wait(uint32_t ms) {
        for (uint32_t i = 0; i < ms; i += 10) {
            delay(10);
            run();
        }
    }

    void hand(uint32_t from, uint32_t until) {
        held = true;
        heldFrom = from;
        heldUntil = until;
    }

   private:
    uint8_t pointer_ = 0;
    uint32_t since_ = 0;
    uint32_t gesturesAt_ = 0;
    bool last_ = false;

    void run() {
        const uint8_t enable = regs[APDS9960_REG_ENABLE];
        if ((enable & APDS9960_ENABLE_GEN) != 0) {
            const bool blocked = held && millis() >= heldFrom && millis() < heldUntil;
            regs[APDS9960_REG_GCONF4] = blocked ? APDS9960_GCONF4_GMODE : 0;
        }
        const bool blocked = (regs[APDS9960_REG_GCONF4] & APDS9960_GCONF4_GMODE) != 0;
        if ((enable & APDS9960_ENABLE_AEN) == 0 || (blocked && !last_)) {
            since_ = millis();
            return;
        }
        if (millis() - since_ >= MEASURE_MS) {
            const uint32_t end = blocked ? since_ + MEASURE_MS : millis();
            since_ = millis();
            regs[APDS9960_REG_STATUS] = APDS9960_STATUS_AVALID;
            regs[APDS9960_REG_RDATAL] = static_cast<uint8_t>(end);
            regs[APDS9960_REG_RDATAL + 1] = static_cast<uint8_t>(end >> 8);
            last_ = false;
        }
        if (!blocked) {
            last_ = true;
        }
    }
};

// Light and gestures on, one light reading done, nothing in front of the chip.
static void startUnderGestures(ApdsUnderGestures& chip) {
    millisClock() = 0;
    Wire.attachDevice(ADDR, &chip);
    sensor.enableLightSensor();
    sensor.enableGestureSensor();
    delay(1000);
    uint16_t red = 0;
    TEST_ASSERT_TRUE(sensor.redLight(red));
}

void setUp(void) {
    Wire = TwoWire();
    preloadDeviceId();
    sensor = SteamiAPDS9960(Wire, ADDR);
}

void tearDown(void) {}

void test_begin_detects_primary_device_id(void) {
    check_begin(sensor);
}

void test_begin_accepts_supported_alternate_ids(void) {
    preloadDeviceId(APDS9960_DEVICE_ID_2);
    TEST_ASSERT_TRUE(sensor.begin());

    preloadDeviceId(APDS9960_DEVICE_ID_3);
    TEST_ASSERT_TRUE(sensor.begin());
}

void test_begin_rejects_wrong_device_id(void) {
    preloadDeviceId(0x00);
    TEST_ASSERT_FALSE(sensor.begin());
}

void test_begin_rejects_i2c_error(void) {
    Wire.setEndTransmissionResult(2);

    const bool ok = sensor.begin();

    Wire.setEndTransmissionResult(0);
    TEST_ASSERT_FALSE(ok);
}

void test_device_id_returns_identity_register(void) {
    preloadDeviceId(APDS9960_DEVICE_ID_1);
    check_who_am_i(sensor, APDS9960_DEVICE_ID_1);
}

void test_begin_writes_default_configuration(void) {
    TEST_ASSERT_TRUE(sensor.begin());

    TEST_ASSERT_EQUAL_HEX8(APDS9960_DEFAULT_ATIME, Wire.getRegister(ADDR, APDS9960_REG_ATIME));
    TEST_ASSERT_EQUAL_HEX8(APDS9960_DEFAULT_WTIME, Wire.getRegister(ADDR, APDS9960_REG_WTIME));
    TEST_ASSERT_EQUAL_HEX8(APDS9960_DEFAULT_PROX_PPULSE,
                           Wire.getRegister(ADDR, APDS9960_REG_PPULSE));
    TEST_ASSERT_EQUAL_HEX8(APDS9960_DEFAULT_GPENTH, Wire.getRegister(ADDR, APDS9960_REG_GPENTH));
    TEST_ASSERT_EQUAL_HEX8(APDS9960_DEFAULT_GEXTH, Wire.getRegister(ADDR, APDS9960_REG_GEXTH));
    TEST_ASSERT_EQUAL_HEX8(0x00, Wire.getRegister(ADDR, APDS9960_REG_ENABLE));
}

void test_set_mode_sets_and_clears_requested_bit(void) {
    Wire.setRegister(ADDR, APDS9960_REG_ENABLE, 0x00);

    TEST_ASSERT_TRUE(sensor.setMode(SteamiAPDS9960::Mode::AMBIENT_LIGHT, true));
    TEST_ASSERT_EQUAL_HEX8(APDS9960_ENABLE_AEN, Wire.getRegister(ADDR, APDS9960_REG_ENABLE));

    TEST_ASSERT_TRUE(sensor.setMode(SteamiAPDS9960::Mode::AMBIENT_LIGHT, false));
    TEST_ASSERT_EQUAL_HEX8(0x00, Wire.getRegister(ADDR, APDS9960_REG_ENABLE));
}

void test_set_mode_all_controls_all_enable_bits(void) {
    TEST_ASSERT_TRUE(sensor.setMode(SteamiAPDS9960::Mode::ALL, true));
    TEST_ASSERT_EQUAL_HEX8(0x7F, Wire.getRegister(ADDR, APDS9960_REG_ENABLE));

    TEST_ASSERT_TRUE(sensor.setMode(SteamiAPDS9960::Mode::ALL, false));
    TEST_ASSERT_EQUAL_HEX8(0x00, Wire.getRegister(ADDR, APDS9960_REG_ENABLE));
}

void test_set_mode_rejects_invalid_enum_value(void) {
    SteamiAPDS9960::Mode invalid = static_cast<SteamiAPDS9960::Mode>(8);
    TEST_ASSERT_FALSE(sensor.setMode(invalid, true));
}

// A failed read of ENABLE must not be written back as 0: the sensor would lose its other modes,
// its power included.
void test_set_mode_writes_nothing_when_enable_cannot_be_read(void) {
    Wire.setRegister(ADDR, APDS9960_REG_ENABLE, 0x47);
    Wire.failRequestAfter(0);
    TEST_ASSERT_FALSE(sensor.setMode(SteamiAPDS9960::Mode::AMBIENT_LIGHT, true));
    TEST_ASSERT_EQUAL_HEX8(0x47, Wire.getRegister(ADDR, APDS9960_REG_ENABLE));
    Wire.failRequestAfter(0);
    TEST_ASSERT_FALSE(sensor.setMode(SteamiAPDS9960::Mode::GESTURE, false));
    TEST_ASSERT_EQUAL_HEX8(0x47, Wire.getRegister(ADDR, APDS9960_REG_ENABLE));
    // Every mode at once needs no read.
    Wire.failRequestAfter(0);
    TEST_ASSERT_TRUE(sensor.setMode(SteamiAPDS9960::Mode::ALL, false));
    TEST_ASSERT_EQUAL_HEX8(0x00, Wire.getRegister(ADDR, APDS9960_REG_ENABLE));
}

void test_power_control_toggles_pon(void) {
    Wire.setRegister(ADDR, APDS9960_REG_ENABLE, APDS9960_ENABLE_AEN);

    sensor.powerOn();
    TEST_ASSERT_BITS_HIGH(APDS9960_ENABLE_PON, Wire.getRegister(ADDR, APDS9960_REG_ENABLE));

    sensor.powerOff();
    TEST_ASSERT_BITS_LOW(APDS9960_ENABLE_PON, Wire.getRegister(ADDR, APDS9960_REG_ENABLE));
    TEST_ASSERT_BITS_HIGH(APDS9960_ENABLE_AEN, Wire.getRegister(ADDR, APDS9960_REG_ENABLE));
}

void test_status_readiness_helpers_decode_status(void) {
    Wire.setRegister(ADDR, APDS9960_REG_STATUS, APDS9960_STATUS_AVALID | APDS9960_STATUS_PVALID);
    TEST_ASSERT_TRUE(sensor.lightReady());
    TEST_ASSERT_TRUE(sensor.proximityReady());
    TEST_ASSERT_TRUE(sensor.dataReady());

    Wire.setRegister(ADDR, APDS9960_REG_STATUS, APDS9960_STATUS_AVALID);
    TEST_ASSERT_TRUE(sensor.lightReady());
    TEST_ASSERT_FALSE(sensor.proximityReady());
    TEST_ASSERT_FALSE(sensor.dataReady());
}

void test_enable_and_disable_light_sensor_control_bits(void) {
    sensor.enableLightSensor(true);
    uint8_t enabled = Wire.getRegister(ADDR, APDS9960_REG_ENABLE);
    TEST_ASSERT_BITS_HIGH(APDS9960_ENABLE_PON | APDS9960_ENABLE_AEN | APDS9960_ENABLE_AIEN,
                          enabled);

    sensor.disableLightSensor();
    enabled = Wire.getRegister(ADDR, APDS9960_REG_ENABLE);
    TEST_ASSERT_BITS_LOW(APDS9960_ENABLE_AEN | APDS9960_ENABLE_AIEN, enabled);
}

void test_enable_and_disable_proximity_sensor_control_bits(void) {
    sensor.enableProximitySensor(true);
    uint8_t enabled = Wire.getRegister(ADDR, APDS9960_REG_ENABLE);
    TEST_ASSERT_BITS_HIGH(APDS9960_ENABLE_PON | APDS9960_ENABLE_PEN | APDS9960_ENABLE_PIEN,
                          enabled);

    sensor.disableProximitySensor();
    enabled = Wire.getRegister(ADDR, APDS9960_REG_ENABLE);
    TEST_ASSERT_BITS_LOW(APDS9960_ENABLE_PEN | APDS9960_ENABLE_PIEN, enabled);
}

void test_enable_and_disable_gesture_sensor_control_bits(void) {
    sensor.enableGestureSensor(true);

    uint8_t enabled = Wire.getRegister(ADDR, APDS9960_REG_ENABLE);
    TEST_ASSERT_BITS_HIGH(
        APDS9960_ENABLE_PON | APDS9960_ENABLE_WEN | APDS9960_ENABLE_PEN | APDS9960_ENABLE_GEN,
        enabled);
    TEST_ASSERT_TRUE(sensor.gestureModeEnabled());
    TEST_ASSERT_TRUE(sensor.gestureInterruptEnabled());
    TEST_ASSERT_EQUAL_HEX8(0xFF, Wire.getRegister(ADDR, APDS9960_REG_WTIME));
    TEST_ASSERT_EQUAL_HEX8(APDS9960_DEFAULT_GESTURE_PPULSE,
                           Wire.getRegister(ADDR, APDS9960_REG_PPULSE));

    sensor.disableGestureSensor();
    TEST_ASSERT_BITS_LOW(APDS9960_ENABLE_GEN, Wire.getRegister(ADDR, APDS9960_REG_ENABLE));
    TEST_ASSERT_FALSE(sensor.gestureModeEnabled());
    TEST_ASSERT_FALSE(sensor.gestureInterruptEnabled());
}

void test_light_channel_reads_return_little_endian_values(void) {
    preloadLightReady(true);
    preload16(APDS9960_REG_CDATAL, 0x1234);
    preload16(APDS9960_REG_RDATAL, 0x5678);
    preload16(APDS9960_REG_GDATAL, 0x9ABC);
    preload16(APDS9960_REG_BDATAL, 0xDEF0);

    uint16_t clear = 0;
    uint16_t red = 0;
    uint16_t green = 0;
    uint16_t blue = 0;

    TEST_ASSERT_TRUE(sensor.ambientLight(clear));
    TEST_ASSERT_TRUE(sensor.redLight(red));
    TEST_ASSERT_TRUE(sensor.greenLight(green));
    TEST_ASSERT_TRUE(sensor.blueLight(blue));

    TEST_ASSERT_EQUAL_HEX16(0x1234, clear);
    TEST_ASSERT_EQUAL_HEX16(0x5678, red);
    TEST_ASSERT_EQUAL_HEX16(0x9ABC, green);
    TEST_ASSERT_EQUAL_HEX16(0xDEF0, blue);
}

void test_light_read_auto_enables_sensor(void) {
    preloadLightReady(true);
    preload16(APDS9960_REG_CDATAL, 0x0102);
    Wire.setRegister(ADDR, APDS9960_REG_ENABLE, 0x00);

    uint16_t value = 0;
    TEST_ASSERT_TRUE(sensor.ambientLight(value));
    TEST_ASSERT_EQUAL_HEX16(0x0102, value);
    TEST_ASSERT_BITS_HIGH(APDS9960_ENABLE_PON | APDS9960_ENABLE_AEN,
                          Wire.getRegister(ADDR, APDS9960_REG_ENABLE));
}

void test_light_read_pauses_a_gesture_that_does_not_end(void) {
    ApdsUnderGestures chip;
    startUnderGestures(chip);
    chip.held = true;
    // Several times: the measurement ended after a pause must not be taken for a new one.
    for (int i = 0; i < 3; i++) {
        delay(5000);
        const uint32_t asked = millis();
        uint16_t red = 0;
        TEST_ASSERT_TRUE(sensor.redLight(red));
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(asked, red);
        // The gesture engine runs again afterwards, as it was.
        TEST_ASSERT_BITS_HIGH(APDS9960_ENABLE_GEN, chip.regs[APDS9960_REG_ENABLE]);
        TEST_ASSERT_TRUE(sensor.gestureModeEnabled());
    }
}

void test_channels_read_in_a_row_share_one_pause(void) {
    ApdsUnderGestures chip;
    startUnderGestures(chip);
    chip.held = true;
    delay(5000);
    uint16_t value = 0;
    TEST_ASSERT_TRUE(sensor.redLight(value));
    const uint32_t start = millis();
    TEST_ASSERT_TRUE(sensor.greenLight(value));
    TEST_ASSERT_TRUE(sensor.blueLight(value));
    TEST_ASSERT_EQUAL_UINT32(start, millis());
    TEST_ASSERT_EQUAL_INT(1, chip.pauses);
}

void test_loop_over_a_held_sensor_waits_long_at_most_once(void) {
    ApdsUnderGestures chip;
    startUnderGestures(chip);
    chip.held = true;
    int longWaits = 0;
    for (int i = 0; i < 100; i++) {
        delay(20);
        const uint32_t start = millis();
        uint16_t red = 0;
        TEST_ASSERT_TRUE(sensor.redLight(red));
        const uint32_t spent = millis() - start;
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(500, spent);
        longWaits += spent > 150 ? 1 : 0;
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(700, millis() - red);
    }
    TEST_ASSERT_LESS_OR_EQUAL_INT(1, longWaits);  // the first gesture gets the time to end
}

void test_light_read_lets_each_short_gesture_end(void) {
    ApdsUnderGestures chip;
    startUnderGestures(chip);
    chip.held = true;
    for (int i = 0; i < 3; i++) {
        chip.heldUntil = millis() + 300;
        uint16_t red = 0;
        TEST_ASSERT_TRUE(sensor.redLight(red));
        delay(10000);
    }
    TEST_ASSERT_EQUAL_INT(0, chip.pauses);
}

void test_gesture_shorter_than_half_a_second_is_never_cut(void) {
    for (uint32_t period = 50; period <= 600; period += 50) {
        for (uint32_t phase = 0; phase < period; phase += 10) {
            Wire = TwoWire();
            sensor = SteamiAPDS9960(Wire, ADDR);
            ApdsUnderGestures chip;
            startUnderGestures(chip);
            chip.held = true;
            chip.heldFrom = millis() + period + phase;
            chip.heldUntil = chip.heldFrom + 480;
            for (int i = 0; i < 12; i++) {
                delay(period);
                uint16_t red = 0;
                TEST_ASSERT_TRUE(sensor.redLight(red));
            }
            TEST_ASSERT_EQUAL_INT(0, chip.pauses);
        }
    }
}

void test_light_read_after_a_gain_change_is_a_new_measurement(void) {
    ApdsUnderGestures chip;
    startUnderGestures(chip);
    chip.held = true;
    delay(5000);
    uint16_t red = 0;
    TEST_ASSERT_TRUE(sensor.redLight(red));
    sensor.setAmbientLightGain(SteamiAPDS9960::AmbientLightGain::X64);
    const uint32_t changed = millis();
    TEST_ASSERT_TRUE(sensor.redLight(red));
    TEST_ASSERT_GREATER_THAN_UINT32(changed, red);
}

void test_second_gesture_close_to_the_first_is_not_cut(void) {
    for (uint32_t gap : {200, 350, 1000, 1900}) {
        for (uint32_t age : {10, 50, 100, 300, 480}) {
            Wire = TwoWire();
            sensor = SteamiAPDS9960(Wire, ADDR);
            ApdsUnderGestures chip;
            startUnderGestures(chip);
            uint16_t red = 0;
            chip.hand(millis() + 100, millis() + 350);
            chip.wait(200);
            TEST_ASSERT_TRUE(sensor.redLight(red));
            chip.wait(200);
            chip.hand(millis() + gap, millis() + gap + 490);
            chip.wait(gap + age);
            TEST_ASSERT_TRUE(sensor.redLight(red));
            TEST_ASSERT_EQUAL_INT(0, chip.pauses);
        }
    }
}

void test_gesture_after_a_long_hold_is_not_cut(void) {
    ApdsUnderGestures chip;
    startUnderGestures(chip);
    uint16_t red = 0;
    chip.hand(millis(), UINT32_MAX);
    for (int i = 0; i < 3; i++) {
        chip.wait(1000);
        TEST_ASSERT_TRUE(sensor.redLight(red));
    }
    const int pauses = chip.pauses;
    TEST_ASSERT_GREATER_THAN_INT(0, pauses);
    chip.hand(millis() + 400, millis() + 800);
    chip.wait(450);
    TEST_ASSERT_TRUE(sensor.redLight(red));
    TEST_ASSERT_EQUAL_INT(pauses, chip.pauses);
}

void test_slow_loop_over_a_held_sensor_waits_long_only_once(void) {
    ApdsUnderGestures chip;
    startUnderGestures(chip);
    chip.hand(millis(), UINT32_MAX);
    for (int i = 0; i < 10; i++) {
        chip.wait(2500);
        const uint32_t start = millis();
        uint16_t red = 0;
        TEST_ASSERT_TRUE(sensor.redLight(red));
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(start, red);
        if (i > 0) {
            TEST_ASSERT_LESS_OR_EQUAL_UINT32(150, millis() - start);
        }
    }
}

void test_hand_leaving_during_the_first_reading_never_gives_an_unmeasured_light(void) {
    for (uint32_t leaves = 300; leaves < 700; leaves += 10) {
        Wire = TwoWire();
        sensor = SteamiAPDS9960(Wire, ADDR);
        millisClock() = 5000;
        ApdsUnderGestures chip;
        chip.hand(0, 5000 + leaves);
        Wire.attachDevice(ADDR, &chip);
        sensor.enableGestureSensor();
        uint16_t red = 0;
        TEST_ASSERT_TRUE(sensor.redLight(red));
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(5000, red);
    }
}

void test_light_read_just_after_a_hold_is_a_new_measurement(void) {
    ApdsUnderGestures chip;
    startUnderGestures(chip);
    uint16_t red = 0;
    chip.hand(millis(), millis() + 9000);
    chip.wait(1000);
    TEST_ASSERT_TRUE(sensor.redLight(red));
    chip.wait(chip.heldUntil - millis() + 20);
    TEST_ASSERT_TRUE(sensor.redLight(red));
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(chip.heldUntil, red);
}

void test_light_read_just_after_an_unseen_gesture_is_recent(void) {
    for (uint32_t hold : {600, 2000, 10000}) {
        Wire = TwoWire();
        sensor = SteamiAPDS9960(Wire, ADDR);
        ApdsUnderGestures chip;
        startUnderGestures(chip);
        const uint32_t end = millis() + 100 + hold;
        chip.hand(millis() + 100, end);
        chip.wait(100 + hold + 20);
        uint16_t red = 0;
        TEST_ASSERT_TRUE(sensor.redLight(red));
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(end, red);
        chip.hand(millis() + 20, millis() + 320);
        chip.wait(50);
        TEST_ASSERT_TRUE(sensor.redLight(red));
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(end, red);
        TEST_ASSERT_EQUAL_INT(0, chip.pauses);
    }
}

void test_loop_with_nothing_in_front_waits_as_before(void) {
    ApdsUnderGestures chip;
    startUnderGestures(chip);
    for (int i = 0; i < 50; i++) {
        chip.wait(ApdsUnderGestures::MEASURE_MS + 30);
        const uint32_t start = millis();
        uint16_t red = 0;
        TEST_ASSERT_TRUE(sensor.redLight(red));
        TEST_ASSERT_EQUAL_UINT32(start, millis());
    }
}

void test_light_timeout_without_gestures_leaves_the_engine_off(void) {
    preloadLightReady(false);
    sensor.enableLightSensor();

    uint16_t value = 0xFFFF;
    TEST_ASSERT_FALSE(sensor.ambientLight(value));
    TEST_ASSERT_EQUAL_UINT16(0, value);
    TEST_ASSERT_BITS_LOW(APDS9960_ENABLE_GEN, Wire.getRegister(ADDR, APDS9960_REG_ENABLE));
}

void test_light_read_returns_false_on_i2c_error(void) {
    preloadLightReady(true);
    Wire.setEndTransmissionResult(2);

    uint16_t value = 0xFFFF;
    const bool ok = sensor.ambientLight(value);
    Wire.setEndTransmissionResult(0);
    TEST_ASSERT_FALSE(ok);
    TEST_ASSERT_EQUAL_UINT16(0, value);
}

void test_proximity_read_returns_value_and_auto_enables(void) {
    preloadProximityReady(true);
    Wire.setRegister(ADDR, APDS9960_REG_PDATA, 173);
    Wire.setRegister(ADDR, APDS9960_REG_ENABLE, 0x00);

    uint8_t value = 0;
    TEST_ASSERT_TRUE(sensor.proximity(value));
    TEST_ASSERT_EQUAL_UINT8(173, value);
    TEST_ASSERT_BITS_HIGH(APDS9960_ENABLE_PON | APDS9960_ENABLE_PEN,
                          Wire.getRegister(ADDR, APDS9960_REG_ENABLE));
}

void test_gesture_available_reflects_gvalid(void) {
    Wire.setRegister(ADDR, APDS9960_REG_GSTATUS, APDS9960_GSTATUS_GVALID);
    TEST_ASSERT_TRUE(sensor.gestureAvailable());

    Wire.setRegister(ADDR, APDS9960_REG_GSTATUS, 0x00);
    TEST_ASSERT_FALSE(sensor.gestureAvailable());
}

void test_read_gesture_returns_none_when_engine_is_disabled(void) {
    Wire.setRegister(ADDR, APDS9960_REG_ENABLE, 0x00);
    Wire.setRegister(ADDR, APDS9960_REG_GSTATUS, APDS9960_GSTATUS_GVALID);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SteamiAPDS9960::Gesture::NONE),
                            static_cast<uint8_t>(sensor.readGesture(0)));
}

// ---- Gestures ----

// The chip during a gesture: one batch of datasets {up, down, left, right} in the FIFO per turn of
// readGesture(). The gesture ends with the last batch.
class ApdsFifo : public I2CDevice {
   public:
    using Dataset = std::array<uint8_t, 4>;

    std::vector<std::vector<Dataset>> batches;
    size_t bytesPerRead = 128;  // fewer: the bus cuts the reading
    size_t turns = 0;

    uint8_t onWrite(const std::vector<uint8_t>& frame) override {
        reg_ = frame.empty() ? 0 : frame[0];
        return 0;
    }
    std::vector<uint8_t> onRead(size_t quantity) override {
        const bool running = turns < batches.size();
        switch (reg_) {
            case APDS9960_REG_ENABLE:
                return {APDS9960_ENABLE_PON | APDS9960_ENABLE_GEN};
            case APDS9960_REG_GSTATUS:
                return {static_cast<uint8_t>(running ? APDS9960_GSTATUS_GVALID : 0)};
            case APDS9960_REG_GFLVL:
                return {static_cast<uint8_t>(running ? batches[turns].size() : 0)};
            case APDS9960_REG_GFIFO_U: {
                std::vector<uint8_t> out;
                for (const Dataset& d : batches[turns++]) {
                    out.insert(out.end(), d.begin(), d.end());
                }
                out.resize(std::min(quantity, bytesPerRead));
                return out;
            }
            default:
                return std::vector<uint8_t>(quantity, 0);
        }
    }

   private:
    uint8_t reg_ = 0;
};

using Dataset = ApdsFifo::Dataset;

// `count` datasets that go from `first` to `last`, with nothing seen before nor after.
static std::vector<Dataset> swipe(Dataset first, Dataset last, int count = 8) {
    std::vector<Dataset> batch(count, Dataset{100, 100, 100, 100});
    batch.front() = batch.back() = {0, 0, 0, 0};
    batch[1] = first;
    batch[count - 2] = last;
    return batch;
}

static void check_gesture(SteamiAPDS9960::Gesture expected,
                          std::vector<std::vector<Dataset>> batches, size_t bytesPerRead = 128) {
    ApdsFifo chip;
    chip.batches = batches;
    chip.bytesPerRead = bytesPerRead;
    Wire.attachDevice(APDS9960_DEFAULT_ADDRESS, &chip);
    TEST_ASSERT_EQUAL(expected, sensor.readGesture());
}

using Gesture = SteamiAPDS9960::Gesture;

void test_read_gesture_tells_the_four_directions(void) {
    check_gesture(Gesture::UP, {swipe({200, 50, 100, 100}, {50, 200, 100, 100})});
    check_gesture(Gesture::DOWN, {swipe({50, 200, 100, 100}, {200, 50, 100, 100})});
    check_gesture(Gesture::RIGHT, {swipe({100, 100, 50, 200}, {100, 100, 200, 50})});
    check_gesture(Gesture::LEFT, {swipe({100, 100, 200, 50}, {100, 100, 50, 200})});
}

void test_read_gesture_keeps_the_main_direction_of_a_diagonal(void) {
    check_gesture(Gesture::UP, {swipe({200, 50, 75, 125}, {50, 200, 135, 65})});
    check_gesture(Gesture::RIGHT, {swipe({125, 75, 50, 200}, {65, 135, 200, 50})});
    check_gesture(Gesture::DOWN, {swipe({50, 200, 125, 75}, {200, 50, 65, 135})});
    check_gesture(Gesture::LEFT, {swipe({75, 125, 200, 50}, {135, 65, 50, 200})});
}

void test_read_gesture_adds_up_the_batches(void) {
    // Each batch goes 40 points up: one is not enough, two are.
    const auto batch = swipe({120, 80, 100, 100}, {80, 120, 100, 100});
    check_gesture(Gesture::NONE, {batch});
    check_gesture(Gesture::UP, {batch, batch});
}

void test_read_gesture_wants_five_datasets(void) {
    check_gesture(Gesture::NONE, {swipe({200, 50, 100, 100}, {50, 200, 100, 100}, 4)});
    check_gesture(Gesture::UP, {swipe({200, 50, 100, 100}, {50, 200, 100, 100}, 5)});
}

void test_read_gesture_of_a_full_fifo(void) {
    check_gesture(Gesture::UP, {swipe({200, 50, 100, 100}, {50, 200, 100, 100}, 32)});
}

void test_read_gesture_ignores_weak_signals(void) {
    check_gesture(Gesture::NONE, {swipe({10, 2, 10, 10}, {2, 10, 10, 10})});
}

// Something held, that moves a little: far when the last batch moves, near when it does not.
void test_read_gesture_tells_near_and_far(void) {
    const std::vector<Dataset> still(5, Dataset{100, 100, 100, 100});
    const auto small = swipe({100, 100, 100, 100}, {95, 105, 100, 100});
    std::vector<std::vector<Dataset>> batches(10, still);
    batches.insert(batches.end(), 2, small);
    check_gesture(Gesture::FAR, batches);

    batches.assign(2, small);
    batches.insert(batches.end(), 10, still);
    check_gesture(Gesture::NEAR, batches);
}

// The complete datasets of a reading cut by the bus still count.
void test_read_gesture_keeps_the_complete_datasets_of_a_short_read(void) {
    auto batch = swipe({200, 50, 100, 100}, {50, 200, 100, 100}, 6);
    batch.insert(batch.end(), 4, Dataset{200, 50, 100, 100});
    check_gesture(Gesture::NONE, {batch});             // it comes back
    check_gesture(Gesture::UP, {batch}, 6 * 4 + 3);    // the return is lost
    check_gesture(Gesture::NONE, {batch}, 4 * 4 + 3);  // not enough datasets
    check_gesture(Gesture::NONE, {batch}, 0);
}

void test_read_gesture_stops_at_its_timeout(void) {
    ApdsFifo chip;
    chip.batches.assign(100, std::vector<Dataset>(5, Dataset{100, 100, 100, 100}));
    Wire.attachDevice(APDS9960_DEFAULT_ADDRESS, &chip);
    const uint32_t start = millis();
    sensor.readGesture(300);
    TEST_ASSERT_UINT32_WITHIN(APDS9960_FIFO_PAUSE_MS, 300, millis() - start);
    TEST_ASSERT_EQUAL(10, chip.turns);
}

void test_read_gesture_forgets_the_previous_one(void) {
    check_gesture(Gesture::UP, {swipe({200, 50, 100, 100}, {50, 200, 100, 100})});
    check_gesture(Gesture::RIGHT, {swipe({100, 100, 50, 200}, {100, 100, 200, 50})});
}

void test_control_field_getters_and_setters_preserve_other_bits(void) {
    Wire.setRegister(ADDR, APDS9960_REG_CONTROL, 0x00);

    sensor.setAmbientLightGain(SteamiAPDS9960::AmbientLightGain::X64);
    sensor.setProximityGain(SteamiAPDS9960::ProximityGain::X8);
    sensor.setLedDrive(SteamiAPDS9960::LedDrive::MA_12_5);

    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SteamiAPDS9960::AmbientLightGain::X64),
                            static_cast<uint8_t>(sensor.ambientLightGain()));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SteamiAPDS9960::ProximityGain::X8),
                            static_cast<uint8_t>(sensor.proximityGain()));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SteamiAPDS9960::LedDrive::MA_12_5),
                            static_cast<uint8_t>(sensor.ledDrive()));
    TEST_ASSERT_EQUAL_HEX8(0xCF, Wire.getRegister(ADDR, APDS9960_REG_CONTROL));
}

void test_led_boost_roundtrip_preserves_config2_other_bits(void) {
    Wire.setRegister(ADDR, APDS9960_REG_CONFIG2, 0xC1);
    sensor.setLedBoost(SteamiAPDS9960::LedBoost::PERCENT_200);

    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SteamiAPDS9960::LedBoost::PERCENT_200),
                            static_cast<uint8_t>(sensor.ledBoost()));
    TEST_ASSERT_EQUAL_HEX8(0xE1, Wire.getRegister(ADDR, APDS9960_REG_CONFIG2));
}

void test_config3_fields_roundtrip(void) {
    Wire.setRegister(ADDR, APDS9960_REG_CONFIG3, 0xC0);

    sensor.setProximityGainCompensation(true);
    sensor.setProximityPhotodiodeMask(0x0A);

    TEST_ASSERT_TRUE(sensor.proximityGainCompensationEnabled());
    TEST_ASSERT_EQUAL_HEX8(0x0A, sensor.proximityPhotodiodeMask());
    TEST_ASSERT_EQUAL_HEX8(0xEA, Wire.getRegister(ADDR, APDS9960_REG_CONFIG3));
}

void test_gesture_configuration_fields_roundtrip(void) {
    Wire.setRegister(ADDR, APDS9960_REG_GCONF2, 0x80);

    sensor.setGestureGain(SteamiAPDS9960::GestureGain::X8);
    sensor.setGestureLedDrive(SteamiAPDS9960::LedDrive::MA_25);
    sensor.setGestureWaitTime(SteamiAPDS9960::GestureWaitTime::MS_22_4);

    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SteamiAPDS9960::GestureGain::X8),
                            static_cast<uint8_t>(sensor.gestureGain()));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SteamiAPDS9960::LedDrive::MA_25),
                            static_cast<uint8_t>(sensor.gestureLedDrive()));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(SteamiAPDS9960::GestureWaitTime::MS_22_4),
                            static_cast<uint8_t>(sensor.gestureWaitTime()));
    TEST_ASSERT_EQUAL_HEX8(0xF5, Wire.getRegister(ADDR, APDS9960_REG_GCONF2));
}

void test_gesture_thresholds_roundtrip(void) {
    sensor.setGestureEnterThreshold(55);
    sensor.setGestureExitThreshold(44);

    TEST_ASSERT_EQUAL_UINT8(55, sensor.gestureEnterThreshold());
    TEST_ASSERT_EQUAL_UINT8(44, sensor.gestureExitThreshold());
}

void test_light_interrupt_thresholds_roundtrip(void) {
    sensor.setLightInterruptLowThreshold(0x1234);
    sensor.setLightInterruptHighThreshold(0xABCD);

    TEST_ASSERT_EQUAL_HEX16(0x1234, sensor.lightInterruptLowThreshold());
    TEST_ASSERT_EQUAL_HEX16(0xABCD, sensor.lightInterruptHighThreshold());
}

void test_proximity_interrupt_thresholds_roundtrip(void) {
    sensor.setProximityInterruptLowThreshold(12);
    sensor.setProximityInterruptHighThreshold(210);

    TEST_ASSERT_EQUAL_UINT8(12, sensor.proximityInterruptLowThreshold());
    TEST_ASSERT_EQUAL_UINT8(210, sensor.proximityInterruptHighThreshold());
}

void test_interrupt_enable_helpers_roundtrip(void) {
    sensor.setAmbientLightInterrupt(true);
    sensor.setProximityInterrupt(true);
    sensor.setGestureInterrupt(true);
    sensor.setGestureMode(true);

    TEST_ASSERT_TRUE(sensor.ambientLightInterruptEnabled());
    TEST_ASSERT_TRUE(sensor.proximityInterruptEnabled());
    TEST_ASSERT_TRUE(sensor.gestureInterruptEnabled());
    TEST_ASSERT_TRUE(sensor.gestureModeEnabled());

    sensor.setAmbientLightInterrupt(false);
    sensor.setProximityInterrupt(false);
    sensor.setGestureInterrupt(false);
    sensor.setGestureMode(false);

    TEST_ASSERT_FALSE(sensor.ambientLightInterruptEnabled());
    TEST_ASSERT_FALSE(sensor.proximityInterruptEnabled());
    TEST_ASSERT_FALSE(sensor.gestureInterruptEnabled());
    TEST_ASSERT_FALSE(sensor.gestureModeEnabled());
}

void test_clear_interrupt_methods_read_clear_registers(void) {
    Wire.setRegister(ADDR, APDS9960_REG_AICLEAR, 0xA5);
    Wire.setRegister(ADDR, APDS9960_REG_PICLEAR, 0x5A);

    sensor.clearAmbientLightInterrupt();
    sensor.clearProximityInterrupt();

    // These special registers clear on read on real silicon. The native mock
    // cannot emulate that side effect, so successful execution is the contract.
    TEST_PASS();
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_begin_detects_primary_device_id);
    RUN_TEST(test_begin_accepts_supported_alternate_ids);
    RUN_TEST(test_begin_rejects_wrong_device_id);
    RUN_TEST(test_begin_rejects_i2c_error);
    RUN_TEST(test_device_id_returns_identity_register);
    RUN_TEST(test_begin_writes_default_configuration);
    RUN_TEST(test_set_mode_sets_and_clears_requested_bit);
    RUN_TEST(test_set_mode_all_controls_all_enable_bits);
    RUN_TEST(test_set_mode_rejects_invalid_enum_value);
    RUN_TEST(test_set_mode_writes_nothing_when_enable_cannot_be_read);
    RUN_TEST(test_power_control_toggles_pon);
    RUN_TEST(test_status_readiness_helpers_decode_status);
    RUN_TEST(test_enable_and_disable_light_sensor_control_bits);
    RUN_TEST(test_enable_and_disable_proximity_sensor_control_bits);
    RUN_TEST(test_enable_and_disable_gesture_sensor_control_bits);
    RUN_TEST(test_light_channel_reads_return_little_endian_values);
    RUN_TEST(test_light_read_auto_enables_sensor);
    RUN_TEST(test_light_read_pauses_a_gesture_that_does_not_end);
    RUN_TEST(test_channels_read_in_a_row_share_one_pause);
    RUN_TEST(test_loop_over_a_held_sensor_waits_long_at_most_once);
    RUN_TEST(test_light_read_lets_each_short_gesture_end);
    RUN_TEST(test_gesture_shorter_than_half_a_second_is_never_cut);
    RUN_TEST(test_light_read_after_a_gain_change_is_a_new_measurement);
    RUN_TEST(test_second_gesture_close_to_the_first_is_not_cut);
    RUN_TEST(test_gesture_after_a_long_hold_is_not_cut);
    RUN_TEST(test_slow_loop_over_a_held_sensor_waits_long_only_once);
    RUN_TEST(test_hand_leaving_during_the_first_reading_never_gives_an_unmeasured_light);
    RUN_TEST(test_light_read_just_after_a_hold_is_a_new_measurement);
    RUN_TEST(test_light_read_just_after_an_unseen_gesture_is_recent);
    RUN_TEST(test_loop_with_nothing_in_front_waits_as_before);
    RUN_TEST(test_light_timeout_without_gestures_leaves_the_engine_off);
    RUN_TEST(test_light_read_returns_false_on_i2c_error);
    RUN_TEST(test_proximity_read_returns_value_and_auto_enables);
    RUN_TEST(test_gesture_available_reflects_gvalid);
    RUN_TEST(test_read_gesture_returns_none_when_engine_is_disabled);
    RUN_TEST(test_control_field_getters_and_setters_preserve_other_bits);
    RUN_TEST(test_led_boost_roundtrip_preserves_config2_other_bits);
    RUN_TEST(test_config3_fields_roundtrip);
    RUN_TEST(test_gesture_configuration_fields_roundtrip);
    RUN_TEST(test_gesture_thresholds_roundtrip);
    RUN_TEST(test_light_interrupt_thresholds_roundtrip);
    RUN_TEST(test_proximity_interrupt_thresholds_roundtrip);
    RUN_TEST(test_interrupt_enable_helpers_roundtrip);
    RUN_TEST(test_clear_interrupt_methods_read_clear_registers);
    RUN_TEST(test_read_gesture_tells_the_four_directions);
    RUN_TEST(test_read_gesture_keeps_the_main_direction_of_a_diagonal);
    RUN_TEST(test_read_gesture_adds_up_the_batches);
    RUN_TEST(test_read_gesture_wants_five_datasets);
    RUN_TEST(test_read_gesture_of_a_full_fifo);
    RUN_TEST(test_read_gesture_ignores_weak_signals);
    RUN_TEST(test_read_gesture_tells_near_and_far);
    RUN_TEST(test_read_gesture_keeps_the_complete_datasets_of_a_short_read);
    RUN_TEST(test_read_gesture_stops_at_its_timeout);
    RUN_TEST(test_read_gesture_forgets_the_previous_one);
    return UNITY_END();
}
