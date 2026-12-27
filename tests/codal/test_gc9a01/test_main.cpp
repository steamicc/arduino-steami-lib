// SPDX-License-Identifier: GPL-3.0-or-later

// The CODAL side of the GC9A01: the pins and the bytes on the wire. The driver itself is tested in
// tests/native/test_gc9a01.

#include <SteamiGC9A01.h>
#include <unity.h>

#include <memory>
#include <vector>

using codal::fakeTimer;

static codal::STM32Pin dc;
static codal::STM32Pin rst;
static codal::STM32Pin cs;
static codal::STM32SPI spi;
static std::unique_ptr<SteamiGC9A01> display;

void setUp() {
    fakeTimer = codal::FakeTimer();
    dc = codal::STM32Pin();
    rst = codal::STM32Pin();
    cs = codal::STM32Pin();
    spi = codal::STM32SPI(dc, cs);
    display = std::make_unique<SteamiGC9A01>(spi, dc, rst, cs);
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

void test_nothing_is_sent_nor_driven_before_begin() {
    display->show();
    TEST_ASSERT_EQUAL(0, spi.sent.size());
    TEST_ASSERT_EQUAL(0, rst.levels.size());
}

void test_begin_resets_the_display() {
    TEST_ASSERT_TRUE(display->begin());
    TEST_ASSERT_EQUAL(3, rst.levels.size());
    TEST_ASSERT_EQUAL(1, rst.levels[0]);
    TEST_ASSERT_EQUAL(0, rst.levels[1]);
    TEST_ASSERT_EQUAL(1, rst.levels[2]);
    TEST_ASSERT_TRUE(fakeTimer.now >= GC9A01_RESET_DELAY_MS + GC9A01_SLEEP_DELAY_MS);
    TEST_ASSERT_EQUAL(1, cs.level());
    TEST_ASSERT_FALSE(spi.open());
}

void test_begin_ends_with_the_display_on() {
    display->begin();
    TEST_ASSERT_EQUAL_HEX8(GC9A01_CMD_INREGEN2, spi.sent.front().value);
    TEST_ASSERT_FALSE(spi.sent.front().isData);
    TEST_ASSERT_EQUAL_HEX8(GC9A01_CMD_DISPON, spi.sent.back().value);
    TEST_ASSERT_FALSE(spi.sent.back().isData);
    assertOnTheWire(spi.sent);
    TEST_ASSERT_EQUAL(0, spi.mode);
}

// Another user of the bus had the MISO pin, the D/C of the display.
void test_takes_the_dc_pin_back() {
    dc.setDigitalValue(1);
    spi.beginTransaction();
    spi.endTransaction();
    TEST_ASSERT_TRUE(dc.taken);
    display->begin();
    assertOnTheWire(spi.sent);
}

void test_show_sends_the_image() {
    display->begin();
    display->fill(0x1234);
    display->pixel(239, 239, 0xABCD);
    spi.sent.clear();
    display->show();

    // CASET and RASET with 4 bytes each, RAMWR, then the image.
    TEST_ASSERT_EQUAL(11 + GC9A01::BUFFER_SIZE, spi.sent.size());
    assertOnTheWire(spi.sent);
    TEST_ASSERT_EQUAL_HEX8(GC9A01_CMD_CASET, spi.sent[0].value);
    TEST_ASSERT_EQUAL_HEX8(GC9A01_CMD_RASET, spi.sent[5].value);
    TEST_ASSERT_EQUAL_HEX8(GC9A01_CMD_RAMWR, spi.sent[10].value);
    for (size_t i = 0; i < spi.sent.size(); i++) {
        TEST_ASSERT_EQUAL(i != 0 && i != 5 && i != 10, spi.sent[i].isData);
    }
    const size_t last = spi.sent.size() - 2;
    for (size_t i = 11; i < last; i += 2) {
        TEST_ASSERT_EQUAL_HEX8(0x12, spi.sent[i].value);
        TEST_ASSERT_EQUAL_HEX8(0x34, spi.sent[i + 1].value);
    }
    TEST_ASSERT_EQUAL_HEX8(0xAB, spi.sent[last].value);
    TEST_ASSERT_EQUAL_HEX8(0xCD, spi.sent[last + 1].value);
}

// The image does not fit twice in the RAM.
void test_the_image_is_not_copied() {
    display->begin();
    TEST_ASSERT_EQUAL(STEAMI_SPI_CHUNK, spi.longest);
    TEST_ASSERT_EQUAL(STEAMI_SPI_SLOW_HZ, spi.frequency);
}

// CS goes up after each transaction: the clock is released there.
void test_each_chunk_has_its_own_cs_pulse() {
    display->begin();
    cs.levels.clear();
    spi.transactions = 0;
    display->show();
    TEST_ASSERT_EQUAL(5 + GC9A01::BUFFER_SIZE / STEAMI_SPI_CHUNK, spi.transactions);
    TEST_ASSERT_EQUAL(2 * spi.transactions, cs.levels.size());
    for (size_t i = 0; i < cs.levels.size(); i++) {
        TEST_ASSERT_EQUAL(i % 2, cs.levels[i]);
    }
}

void test_show_rows_sends_only_these_rows() {
    display->begin();
    spi.sent.clear();
    display->showRows(100, 3);
    TEST_ASSERT_EQUAL(11 + 3 * 480, spi.sent.size());
    TEST_ASSERT_EQUAL(100, spi.sent[7].value);
    TEST_ASSERT_EQUAL(102, spi.sent[9].value);
}

// An STM32SPI that sends a block by itself.
struct BlockSpi : codal::STM32SPI {
    using STM32SPI::STM32SPI;
    int transfer(const uint8_t* data, uint32_t length) {
        TEST_ASSERT_TRUE(open());
        blocks.push_back(data);
        for (uint32_t i = 0; i < length; i++) {
            record(data[i]);
        }
        return DEVICE_OK;
    }
    std::vector<const uint8_t*> blocks;
};

void test_one_block_when_the_bus_can() {
    BlockSpi fast(dc, cs);
    const std::vector<uint8_t> image(100000, 0x5A);
    cs.setDigitalValue(1);
    cs.levels.clear();
    steamiSpiSend(fast, cs, 16000000, image.data(), image.size());
    TEST_ASSERT_EQUAL(1, fast.blocks.size());
    TEST_ASSERT_EQUAL_PTR(image.data(), fast.blocks[0]);
    TEST_ASSERT_EQUAL(image.size(), fast.sent.size());
    TEST_ASSERT_TRUE(fast.sent.back().selected);
    TEST_ASSERT_TRUE(fast.sent.back().dcDriven);
    TEST_ASSERT_EQUAL(0, fast.longest);
    TEST_ASSERT_EQUAL(16000000, fast.frequency);
    TEST_ASSERT_EQUAL(2, cs.levels.size());
    TEST_ASSERT_EQUAL(1, cs.level());
    TEST_ASSERT_FALSE(fast.open());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_nothing_is_sent_nor_driven_before_begin);
    RUN_TEST(test_begin_resets_the_display);
    RUN_TEST(test_begin_ends_with_the_display_on);
    RUN_TEST(test_takes_the_dc_pin_back);
    RUN_TEST(test_show_sends_the_image);
    RUN_TEST(test_the_image_is_not_copied);
    RUN_TEST(test_each_chunk_has_its_own_cs_pulse);
    RUN_TEST(test_show_rows_sends_only_these_rows);
    RUN_TEST(test_one_block_when_the_bus_can);
    return UNITY_END();
}
