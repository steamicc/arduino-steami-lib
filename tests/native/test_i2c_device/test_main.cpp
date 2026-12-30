// SPDX-License-Identifier: GPL-3.0-or-later

// What a driver core gets from its platform, here Arduino: the frames on the bus, the errors and
// the time.

#include <Arduino.h>
#include <SteamiI2cDevice.h>
#include <SteamiTime.h>
#include <Wire.h>
#include <unity.h>

#include <vector>

constexpr uint8_t ADDRESS = 0x42;

// A chip that answers with the bytes 0, 1, 2..., `limit` at most.
class CountingChip : public I2CDevice {
   public:
    uint8_t onWrite(const std::vector<uint8_t>&) override { return 0; }
    std::vector<uint8_t> onRead(size_t quantity) override {
        asked = quantity;
        std::vector<uint8_t> bytes;
        for (size_t i = 0; i < quantity && i < limit; i++) {
            bytes.push_back(static_cast<uint8_t>(i));
        }
        return bytes;
    }
    size_t limit = 1000;
    size_t asked = 0;
};

void setUp() {}
void tearDown() {}

void test_send_puts_one_frame_on_the_bus(void) {
    TwoWire wire;
    SteamiI2cDevice device(wire, ADDRESS);
    const uint8_t data[] = {0x10, 0x20, 0x30};

    TEST_ASSERT_TRUE(device.i2cSend(data, sizeof(data)));

    TEST_ASSERT_EQUAL(1, wire.getFrames().size());
    TEST_ASSERT_EQUAL_HEX8(ADDRESS, wire.getFrames()[0].address);
    TEST_ASSERT_EQUAL(3, wire.getFrames()[0].bytes.size());
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, wire.getFrames()[0].bytes.data(), 3);
    TEST_ASSERT_TRUE(wire.getFrames()[0].stop);
}

void test_an_empty_frame_asks_if_the_chip_is_there(void) {
    TwoWire wire;
    TEST_ASSERT_TRUE(SteamiI2cDevice(wire, ADDRESS).i2cSend(nullptr, 0));
    TEST_ASSERT_EQUAL(0, wire.getFrames()[0].bytes.size());

    wire.setAbsent(ADDRESS);
    TEST_ASSERT_FALSE(SteamiI2cDevice(wire, ADDRESS).i2cSend(nullptr, 0));
}

void test_write_sends_the_register_and_its_bytes_together(void) {
    TwoWire wire;
    const uint8_t data[] = {1, 2};

    TEST_ASSERT_TRUE(SteamiI2cDevice(wire, ADDRESS).i2cWrite(0x50, data, 2));

    TEST_ASSERT_EQUAL(1, wire.getFrames().size());
    const uint8_t expected[] = {0x50, 1, 2};
    TEST_ASSERT_EQUAL(3, wire.getFrames()[0].bytes.size());
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, wire.getFrames()[0].bytes.data(), 3);
}

void test_write_takes_eight_bytes_and_refuses_nine(void) {
    TwoWire wire;
    SteamiI2cDevice device(wire, ADDRESS);
    const uint8_t data[9] = {};

    TEST_ASSERT_TRUE(device.i2cWrite(0x50, data, 8));
    TEST_ASSERT_FALSE(device.i2cWrite(0x50, data, 9));
    TEST_ASSERT_EQUAL(1, wire.getFrames().size());
}

void test_write_tells_a_refusal(void) {
    TwoWire wire;
    wire.setEndTransmissionResult(3);
    const uint8_t data = 1;
    TEST_ASSERT_FALSE(SteamiI2cDevice(wire, ADDRESS).i2cWrite(0x50, &data, 1));
}

void test_read_keeps_the_bus_after_the_register(void) {
    TwoWire wire;
    wire.setRegister(ADDRESS, 0x50, 0xAB);
    wire.setRegister(ADDRESS, 0x51, 0xCD);
    uint8_t data[2] = {};

    TEST_ASSERT_TRUE(SteamiI2cDevice(wire, ADDRESS).i2cRead(0x50, data, 2));

    TEST_ASSERT_EQUAL_HEX8(0xAB, data[0]);
    TEST_ASSERT_EQUAL_HEX8(0xCD, data[1]);
    TEST_ASSERT_EQUAL(1, wire.getFrames().size());
    TEST_ASSERT_FALSE(wire.getFrames()[0].stop);
}

void test_update_keeps_the_other_bits(void) {
    TwoWire wire;
    wire.setRegister(ADDRESS, 0x50, 0xA5);
    TEST_ASSERT_TRUE(SteamiI2cDevice(wire, ADDRESS).i2cUpdate(0x50, 0x0F, 0xFC));
    TEST_ASSERT_EQUAL_HEX8(0xAC, wire.getRegister(ADDRESS, 0x50));
}

void test_update_writes_nothing_after_a_failed_read(void) {
    TwoWire wire;
    wire.setRegister(ADDRESS, 0x50, 0xA5);
    wire.failRequestAfter(0);
    TEST_ASSERT_FALSE(SteamiI2cDevice(wire, ADDRESS).i2cUpdate(0x50, 0x0F, 0x0C));
    TEST_ASSERT_EQUAL_HEX8(0xA5, wire.getRegister(ADDRESS, 0x50));
    TEST_ASSERT_EQUAL(0, wire.getWrites().size());
}

void test_read_sends_the_register_unchanged(void) {
    TwoWire wire;
    uint8_t data;
    SteamiI2cDevice(wire, ADDRESS).i2cRead(0xA8, &data, 1);
    TEST_ASSERT_EQUAL_HEX8(0xA8, wire.getFrames()[0].bytes[0]);
}

void test_read_asks_nothing_after_a_refused_register(void) {
    TwoWire wire;
    CountingChip chip;
    wire.attachDevice(ADDRESS, &chip);
    wire.setEndTransmissionResult(2);
    uint8_t data[2] = {7, 7};

    TEST_ASSERT_FALSE(SteamiI2cDevice(wire, ADDRESS).i2cRead(0x50, data, 2));

    TEST_ASSERT_EQUAL(0, chip.asked);
    TEST_ASSERT_EQUAL_HEX8(0, data[0]);
    TEST_ASSERT_EQUAL_HEX8(0, data[1]);
}

void test_a_short_read_fails_and_leaves_zeros(void) {
    TwoWire wire;
    CountingChip chip;
    chip.limit = 3;
    wire.attachDevice(ADDRESS, &chip);
    uint8_t data[4] = {7, 7, 7, 7};

    TEST_ASSERT_FALSE(SteamiI2cDevice(wire, ADDRESS).i2cRead(0x50, data, 4));

    const uint8_t zeros[4] = {};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(zeros, data, 4);
}

void test_receive_counts_what_arrived(void) {
    TwoWire wire;
    CountingChip chip;
    chip.limit = 3;
    wire.attachDevice(ADDRESS, &chip);
    uint8_t data[4] = {7, 7, 7, 7};

    TEST_ASSERT_EQUAL(3, SteamiI2cDevice(wire, ADDRESS).i2cReceive(data, 4));

    const uint8_t expected[4] = {0, 1, 2, 7};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, data, 4);
}

// The answer of the DAPLink bridge: 256 does not fit in 8 bits.
void test_receive_takes_256_bytes(void) {
    TwoWire wire;
    CountingChip chip;
    wire.attachDevice(ADDRESS, &chip);
    uint8_t data[256] = {};

    TEST_ASSERT_EQUAL(256, SteamiI2cDevice(wire, ADDRESS).i2cReceive(data, sizeof(data)));

    TEST_ASSERT_EQUAL(256, chip.asked);
    TEST_ASSERT_EQUAL_HEX8(0xFF, data[255]);
}

void test_receive_from_an_absent_chip_gives_nothing(void) {
    TwoWire wire;
    wire.setAbsent(ADDRESS);
    uint8_t data;
    TEST_ASSERT_EQUAL(0, SteamiI2cDevice(wire, ADDRESS).i2cReceive(&data, 1));
}

void test_a_sleep_moves_the_time(void) {
    const uint32_t start = steamiMillis();
    steamiSleepMs(25);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(25, steamiMillis() - start);
    TEST_ASSERT_EQUAL_UINT32(millis(), steamiMillis());
}

// A blocked bus stays blocked until begin(): seen on a V1c, where only a restart of the board freed
// it. The transfer that finds it blocked fails, and the next one works.
void test_a_refused_frame_frees_a_blocked_bus(void) {
    TwoWire wire;
    wire.begin();
    wire.setClock(400000);
    SteamiI2cDevice device(wire, ADDRESS);
    const uint8_t data[] = {0x10, 0x20};
    wire.block();

    TEST_ASSERT_FALSE(device.i2cSend(data, sizeof(data)));

    TEST_ASSERT_FALSE(wire.blocked());
    TEST_ASSERT_TRUE(device.i2cSend(data, sizeof(data)));
    TEST_ASSERT_EQUAL(400000, wire.clock());  // begin() alone would leave 100 kHz
}

void test_a_failed_read_frees_a_blocked_bus(void) {
    TwoWire wire;
    wire.begin();
    wire.setClock(400000);
    SteamiI2cDevice device(wire, ADDRESS);
    uint8_t byte;
    wire.block();

    TEST_ASSERT_EQUAL(0, device.i2cReceive(&byte, 1));

    TEST_ASSERT_FALSE(wire.blocked());
    TEST_ASSERT_EQUAL(1, device.i2cReceive(&byte, 1));
    TEST_ASSERT_EQUAL(400000, wire.clock());
}

// A chip that does not answer is not a blocked bus.
void test_an_absent_chip_does_not_start_the_bus_again(void) {
    TwoWire wire;
    wire.begin();
    wire.setAbsent(ADDRESS);
    SteamiI2cDevice device(wire, ADDRESS);
    uint8_t byte;
    const size_t begins = wire.begins();

    TEST_ASSERT_FALSE(device.i2cSend(nullptr, 0));
    TEST_ASSERT_EQUAL(0, device.i2cReceive(&byte, 1));

    TEST_ASSERT_EQUAL(begins, wire.begins());
}

// A core that inherits from the device uses the padding after the address.
struct Core : private SteamiI2cDevice {
    explicit Core(TwoWire& wire) : SteamiI2cDevice(wire, ADDRESS) {}
    uint8_t field = 0;
};

void test_a_core_costs_no_padding(void) {
    TEST_ASSERT_EQUAL(sizeof(SteamiI2cDevice), sizeof(Core));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_send_puts_one_frame_on_the_bus);
    RUN_TEST(test_an_empty_frame_asks_if_the_chip_is_there);
    RUN_TEST(test_write_sends_the_register_and_its_bytes_together);
    RUN_TEST(test_write_takes_eight_bytes_and_refuses_nine);
    RUN_TEST(test_write_tells_a_refusal);
    RUN_TEST(test_read_keeps_the_bus_after_the_register);
    RUN_TEST(test_update_keeps_the_other_bits);
    RUN_TEST(test_update_writes_nothing_after_a_failed_read);
    RUN_TEST(test_read_sends_the_register_unchanged);
    RUN_TEST(test_read_asks_nothing_after_a_refused_register);
    RUN_TEST(test_a_short_read_fails_and_leaves_zeros);
    RUN_TEST(test_receive_counts_what_arrived);
    RUN_TEST(test_receive_takes_256_bytes);
    RUN_TEST(test_receive_from_an_absent_chip_gives_nothing);
    RUN_TEST(test_a_refused_frame_frees_a_blocked_bus);
    RUN_TEST(test_a_failed_read_frees_a_blocked_bus);
    RUN_TEST(test_an_absent_chip_does_not_start_the_bus_again);
    RUN_TEST(test_a_sleep_moves_the_time);
    RUN_TEST(test_a_core_costs_no_padding);
    return UNITY_END();
}
