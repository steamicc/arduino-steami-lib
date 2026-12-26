// SPDX-License-Identifier: GPL-3.0-or-later

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <unity.h>

#include <cstdint>
#include <string>
#include <vector>

#include "SteamiBoard.h"
#include "SteamiBoot.h"
#include "SteamiGC9A01_const.h"
#include "SteamiSSD1327_const.h"

namespace {

struct SpiEvent {
    bool isData;
    uint8_t byte;
};

SPIClass g_spi(SPI_INT_MOSI, SPI_INT_MISO, SPI_INT_SCK);
std::vector<SpiEvent> g_events;
std::vector<std::string> g_logs;

void captureLog(const char* line) {
    g_logs.emplace_back(line);
}

void resetMocks() {
    Wire = TwoWire();
    SPIClass::testEpoch += 1;
    g_spi = SPIClass(SPI_INT_MOSI, SPI_INT_MISO, SPI_INT_SCK);
    g_events.clear();
    g_logs.clear();
    gpioPinState().clear();
    gpioPinMode().clear();
    // Emulate STM32duino handing MISO back to the SPI peripheral on every beginTransaction().
    g_spi.onBeginTransaction = []() { pinMode(SPI_INT_MISO, INPUT); };
    g_spi.onTransfer = [](uint8_t b) {
        TEST_ASSERT_EQUAL_INT(OUTPUT, gpioPinMode()[SPI_INT_MISO]);
        TEST_ASSERT_EQUAL_INT(LOW, gpioPinState()[CS_DISPLAY]);
        g_events.push_back({gpioPinState()[SPI_INT_MISO] == HIGH, b});
    };
}

}  // namespace

void setUp(void) {
    resetMocks();
}

void tearDown(void) {
    g_spi.onTransfer = nullptr;
    g_spi.onBeginTransaction = nullptr;
}

static void test_v1c_gc9a01_idle_eyes(void) {
    Wire.setRegister(0x76, 0xD0, 0x60);  // BME280 -> V1c

    const bool ok = steamiShowIdleEyes(Wire, g_spi, SPI_INT_MISO, RST_DISPLAY, CS_DISPLAY);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_TRUE(g_spi.begun());
    TEST_ASSERT_EQUAL_UINT32(16000000, g_spi.lastClock);
    // Must not touch DAPLink config bridge (0x3B) at boot.
    TEST_ASSERT_EQUAL_UINT32(0, Wire.transactions(0x3B));

    // Locate RAMWR (0x2C) and DISPON (0x29) commands.
    size_t ramwrIndex = g_events.size();
    size_t disponIndex = g_events.size();
    for (size_t i = 0; i < g_events.size(); i++) {
        if (!g_events[i].isData && g_events[i].byte == GC9A01_CMD_RAMWR) {
            ramwrIndex = i;
        }
        if (!g_events[i].isData && g_events[i].byte == GC9A01_CMD_DISPON) {
            disponIndex = i;
        }
    }
    TEST_ASSERT_LESS_THAN_UINT32(g_events.size(), ramwrIndex);
    TEST_ASSERT_LESS_THAN_UINT32(g_events.size(), disponIndex);
    TEST_ASSERT_GREATER_THAN_UINT32(ramwrIndex, disponIndex);

    // Collect full 240x240 RGB565 frame written between RAMWR and DISPON.
    std::vector<uint8_t> frame;
    frame.reserve(static_cast<size_t>(GC9A01_WIDTH) * GC9A01_HEIGHT * 2);
    for (size_t i = ramwrIndex + 1; i < disponIndex; i++) {
        TEST_ASSERT_TRUE(g_events[i].isData);
        frame.push_back(g_events[i].byte);
    }
    TEST_ASSERT_EQUAL_UINT32(static_cast<size_t>(GC9A01_WIDTH) * GC9A01_HEIGHT * 2, frame.size());

    auto pixelAt = [&](int x, int y) -> uint16_t {
        const size_t idx = (static_cast<size_t>(y) * GC9A01_WIDTH + static_cast<size_t>(x)) * 2;
        return static_cast<uint16_t>((static_cast<uint16_t>(frame[idx]) << 8) | frame[idx + 1]);
    };

    // Corners and centre are black; top of both eye arcs is pure yellow (0xFFE0).
    TEST_ASSERT_EQUAL_HEX16(GC9A01_BLACK, pixelAt(0, 0));
    TEST_ASSERT_EQUAL_HEX16(GC9A01_BLACK, pixelAt(120, 120));
    TEST_ASSERT_EQUAL_HEX16(GC9A01_YELLOW, pixelAt(61, 81));
    TEST_ASSERT_EQUAL_HEX16(GC9A01_YELLOW, pixelAt(179, 81));
    // Hollow interior under each eye arch is black.
    TEST_ASSERT_EQUAL_HEX16(GC9A01_BLACK, pixelAt(61, 118));
    TEST_ASSERT_EQUAL_HEX16(GC9A01_BLACK, pixelAt(179, 118));
    // Left and right eye arcs are horizontally symmetric across x = 120.
    size_t yellowPixels = 0;
    for (int y = 0; y < GC9A01_HEIGHT; y++) {
        for (int x = 0; x < GC9A01_WIDTH; x++) {
            const uint16_t p = pixelAt(x, y);
            TEST_ASSERT_TRUE(p == GC9A01_BLACK || p == GC9A01_YELLOW);
            if (p == GC9A01_YELLOW) {
                yellowPixels += 1;
                TEST_ASSERT_EQUAL_HEX16(GC9A01_YELLOW, pixelAt(GC9A01_WIDTH - x, y));
            }
        }
    }
    TEST_ASSERT_GREATER_THAN_UINT32(1000, yellowPixels);
}

static void test_v1ab_ssd1327_idle_eyes(void) {
    Wire.setAbsent(0x76);                // No BME280
    Wire.setRegister(0x5F, 0x0F, 0xBC);  // WSEN-HIDS -> V1a/V1b

    const bool ok = steamiShowIdleEyes(Wire, g_spi, SPI_INT_MISO, RST_DISPLAY, CS_DISPLAY);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_TRUE(g_spi.begun());
    TEST_ASSERT_EQUAL_UINT32(10000000, g_spi.lastClock);
    TEST_ASSERT_EQUAL_UINT32(0, Wire.transactions(0x3B));

    // SET_DISP | 0x01 (0xAF) must be the final command, after all 8192 bytes of GS4 pixels.
    TEST_ASSERT_FALSE(g_events.empty());
    TEST_ASSERT_FALSE(g_events.back().isData);
    TEST_ASSERT_EQUAL_HEX8(static_cast<uint8_t>(SET_DISP | 0x01U), g_events.back().byte);

    std::vector<uint8_t> frame;
    frame.reserve(8192);
    for (const SpiEvent& ev : g_events) {
        if (ev.isData) {
            frame.push_back(ev.byte);
        }
    }
    TEST_ASSERT_EQUAL_UINT32(8192, frame.size());

    auto nibbleAt = [&](int x, int y) -> uint8_t {
        const uint8_t byte = frame[static_cast<size_t>(y) * 64 + static_cast<size_t>(x >> 1)];
        return static_cast<uint8_t>((x & 1) != 0 ? (byte & 0x0FU) : (byte >> 4));
    };

    TEST_ASSERT_EQUAL_HEX8(0x0, nibbleAt(0, 0));
    TEST_ASSERT_EQUAL_HEX8(0x0, nibbleAt(64, 64));
    TEST_ASSERT_EQUAL_HEX8(0xF, nibbleAt(32, 43));
    TEST_ASSERT_EQUAL_HEX8(0xF, nibbleAt(95, 43));
    TEST_ASSERT_EQUAL_HEX8(0x0, nibbleAt(32, 63));
    TEST_ASSERT_EQUAL_HEX8(0x0, nibbleAt(95, 63));

    size_t litPixels = 0;
    for (int y = 0; y < 128; y++) {
        for (int x = 0; x < 128; x++) {
            const uint8_t px = nibbleAt(x, y);
            TEST_ASSERT_TRUE(px == 0x0 || px == 0xF);
            if (px == 0xF) {
                litPixels += 1;
            }
        }
    }
    TEST_ASSERT_GREATER_THAN_UINT32(250, litPixels);
}

static void test_unknown_board_skips_spi(void) {
    Wire.setAbsent(0x76);
    Wire.setAbsent(0x5F);
    Wire.setAbsent(0x5D);
    Wire.setAbsent(0x39);

    const bool ok = steamiShowIdleEyes(Wire, g_spi, SPI_INT_MISO, RST_DISPLAY, CS_DISPLAY);
    TEST_ASSERT_FALSE(ok);
    TEST_ASSERT_FALSE(g_spi.begun());
    TEST_ASSERT_TRUE(g_events.empty());
}

static void test_forced_release_avoids_i2c_traffic(void) {
    const bool ok =
        steamiShowIdleEyes(Wire, g_spi, SPI_INT_MISO, RST_DISPLAY, CS_DISPLAY, SteamiRelease::V1C);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT32(0, Wire.totalTransactions());
    TEST_ASSERT_TRUE(g_spi.begun());
}

static void test_boot_eyes_leave_steami_board_silent_and_untouched(void) {
    Wire.setRegister(0x76, 0xD0, 0x60);  // BME280 -> V1c
    Steami.end();
    Steami.setLogger(&captureLog);

    TEST_ASSERT_TRUE(steamiShowIdleEyes(Wire, g_spi, SPI_INT_MISO, RST_DISPLAY, CS_DISPLAY));
    TEST_ASSERT_TRUE(g_logs.empty());
    // Steami must still detect normally when the sketch calls begin() later.
    TEST_ASSERT_TRUE(Steami.begin());
    TEST_ASSERT_TRUE(Steami.isV1c());
    TEST_ASSERT_FALSE(g_logs.empty());

    Steami.end();
    Steami.setLogger(nullptr);
}

static void test_disable_flag(void) {
    TEST_ASSERT_FALSE(steamiBootEyesDisabled());
    steamiDisableBootEyes();
    TEST_ASSERT_TRUE(steamiBootEyesDisabled());
}

// The eyes shown before setup() go through the bus that the display takes afterwards.
static void test_board_eyes_use_the_internal_bus(void) {
    static size_t sent;
    static bool onlyInternal;
    sent = 0;
    onlyInternal = true;
    Wire.setRegister(0x76, 0xD0, 0x60);  // BME280 -> V1c
    SPIClass::onAnyTransfer = [](const SPIClass& bus, uint8_t) {
        sent++;
        onlyInternal = onlyInternal && &bus == &Steami.spi();
    };
    const bool ok = steamiShowIdleEyes();
    SPIClass::onAnyTransfer = nullptr;
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_TRUE(sent > 0);
    TEST_ASSERT_TRUE(onlyInternal);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_board_eyes_use_the_internal_bus);
    RUN_TEST(test_v1c_gc9a01_idle_eyes);
    RUN_TEST(test_v1ab_ssd1327_idle_eyes);
    RUN_TEST(test_unknown_board_skips_spi);
    RUN_TEST(test_forced_release_avoids_i2c_traffic);
    RUN_TEST(test_boot_eyes_leave_steami_board_silent_and_untouched);
    RUN_TEST(test_disable_flag);
    return UNITY_END();
}
