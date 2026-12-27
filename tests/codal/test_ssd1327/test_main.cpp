// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the SSD1327: the pins and the bytes on the wire. The driver itself is tested in
// tests/native/test_ssd1327.

#include <SteamiSSD1327.h>
#include <unity.h>

#include <optional>
#include <vector>

using codal::fakeTimer;

static codal::STM32Pin dc;
static codal::STM32Pin rst;
static codal::STM32Pin cs;
static codal::STM32SPI spi;
static std::optional<SteamiSSD1327> display;

constexpr size_t IMAGE = 128 * 128 / 2;

void setUp() {
    fakeTimer = codal::FakeTimer();
    dc = codal::STM32Pin();
    rst = codal::STM32Pin();
    cs = codal::STM32Pin();
    spi = codal::STM32SPI(dc, cs);
    display.emplace(spi, dc, rst, cs);
}
void tearDown() {
    display.reset();
}

static void assertOnTheWire(const std::vector<codal::STM32SPI::Byte>& bytes) {
    for (const auto& byte : bytes) {
        TEST_ASSERT_TRUE(byte.selected);
        TEST_ASSERT_TRUE(byte.dcDriven);
    }
}

void test_the_constructor_drives_nothing() {
    TEST_ASSERT_EQUAL(0, spi.transactions);
    TEST_ASSERT_EQUAL(0, rst.levels.size());
    TEST_ASSERT_EQUAL(0, cs.levels.size());
}

void test_begin_resets_then_configures_the_display() {
    dc.setDigitalValue(1);
    spi.beginTransaction();  // another user of the bus takes the D/C pin
    spi.endTransaction();
    TEST_ASSERT_TRUE(display->begin());
    TEST_ASSERT_EQUAL(3, rst.levels.size());
    TEST_ASSERT_EQUAL(0, rst.levels[1]);
    TEST_ASSERT_EQUAL(1, rst.levels[2]);
    TEST_ASSERT_EQUAL_HEX8(SET_COMMAND_LOCK, spi.sent[0].value);
    TEST_ASSERT_EQUAL_HEX8(0x12, spi.sent[1].value);
    TEST_ASSERT_EQUAL_HEX8(SET_DISP | 0x01, spi.sent.back().value);
    TEST_ASSERT_FALSE(spi.sent.back().isData);
    assertOnTheWire(spi.sent);
    TEST_ASSERT_EQUAL(0, spi.mode);
    TEST_ASSERT_EQUAL(1, cs.level());
    TEST_ASSERT_FALSE(spi.open());
}

void test_show_sends_the_image() {
    display->begin();
    display->fill(3);
    display->pixel(127, 127, 9);
    spi.sent.clear();
    display->show();

    const uint8_t window[] = {SET_COL_ADDR, 0, 63, SET_ROW_ADDR, 0, 127};
    TEST_ASSERT_EQUAL(sizeof(window) + IMAGE, spi.sent.size());
    assertOnTheWire(spi.sent);
    // The parameters are commands for this chip.
    for (size_t i = 0; i < sizeof(window); i++) {
        TEST_ASSERT_EQUAL_HEX8(window[i], spi.sent[i].value);
        TEST_ASSERT_FALSE(spi.sent[i].isData);
    }
    for (size_t i = sizeof(window); i < spi.sent.size() - 1; i++) {
        TEST_ASSERT_EQUAL_HEX8(0x33, spi.sent[i].value);
        TEST_ASSERT_TRUE(spi.sent[i].isData);
    }
    TEST_ASSERT_EQUAL_HEX8(0x39, spi.sent.back().value);
}

void test_show_rows_sends_only_these_rows() {
    display->begin();
    spi.sent.clear();
    display->showRows(100, 3);
    TEST_ASSERT_EQUAL(6 + 3 * 64, spi.sent.size());
    TEST_ASSERT_EQUAL(100, spi.sent[4].value);
    TEST_ASSERT_EQUAL(102, spi.sent[5].value);
}

void test_the_clock_suits_the_display() {
    display->begin();
    TEST_ASSERT_TRUE(spi.frequency <= 10000000);
    TEST_ASSERT_EQUAL(STEAMI_SPI_CHUNK, spi.longest);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_constructor_drives_nothing);
    RUN_TEST(test_begin_resets_then_configures_the_display);
    RUN_TEST(test_show_sends_the_image);
    RUN_TEST(test_show_rows_sends_only_these_rows);
    RUN_TEST(test_the_clock_suits_the_display);
    return UNITY_END();
}
