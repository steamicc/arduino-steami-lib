// SPDX-License-Identifier: GPL-3.0-or-later

#define STEAMI_BOOT_IMPL
#include "SteamiBoot.h"

#include <Arduino.h>
#include <stddef.h>
#include <string.h>

#include "SteamiBoard.h"
#include "SteamiGC9A01_const.h"
#include "SteamiSSD1327_const.h"
#include "SteamiTrig.h"

namespace {

bool gBootEyesDisabled = false;

// GC9A01 (V1c, 240x240 RGB565) idle eyes geometry, matching MicroPython steami/_boot.py.
constexpr int32_t kV1cCxLeft = 61;
constexpr int32_t kV1cCxRight = 179;
constexpr int32_t kV1cCy = 127;
constexpr int32_t kV1cROut = 46;
constexpr int32_t kV1cRIn = 32;
constexpr int32_t kV1cYTop = 81;
constexpr int32_t kV1cYBot = 118;
constexpr uint8_t kV1cYellowHi = static_cast<uint8_t>(GC9A01_YELLOW >> 8);
constexpr uint8_t kV1cYellowLo = static_cast<uint8_t>(GC9A01_YELLOW & 0xFFU);
constexpr uint32_t kV1cSpiRate = 16000000;
constexpr uint32_t kV1cResetPulseMs = 10;
constexpr uint32_t kV1cDisponDelayMs = 20;

// SSD1327 (V1a/V1b, 128x128 GS4_HMSB) scaled proportionally (128 / 240).
constexpr uint16_t kV1abWidth = 128;
constexpr uint16_t kV1abHeight = 128;
constexpr int32_t kV1abCxLeft = 32;
constexpr int32_t kV1abCxRight = 95;
constexpr int32_t kV1abCy = 68;
constexpr int32_t kV1abROut = 25;
constexpr int32_t kV1abRIn = 17;
constexpr int32_t kV1abYTop = 43;
constexpr int32_t kV1abYBot = 63;
constexpr uint32_t kV1abSpiRate = 10000000;

struct Probe {
    uint8_t address;
    uint8_t reg;
    uint8_t ids[3];
    uint8_t idCount;
    SteamiRelease release;
};

constexpr Probe kBootProbes[] = {
    {0x76, 0xD0, {0x60, 0, 0}, 1, SteamiRelease::V1C},
    {0x5F, 0x0F, {0xBC, 0, 0}, 1, SteamiRelease::V1AB},
    {0x5D, 0x0F, {0xB3, 0, 0}, 1, SteamiRelease::V1AB},
    {0x39, 0x92, {0xAB, 0x9C, 0xA8}, 3, SteamiRelease::V1AB},
};

struct Span {
    int32_t x0;
    int32_t x1;
};

size_t eyeSpans(int32_t y, int32_t cy, int32_t rOut, int32_t rIn, int32_t cxLeft, int32_t cxRight,
                Span out[4]) {
    const int32_t dy = cy - y;
    const int32_t dy2 = dy * dy;
    const int32_t rOut2 = rOut * rOut;
    if (dy2 > rOut2) {
        return 0;
    }
    const int32_t dxOut = static_cast<int32_t>(steamiIsqrt(static_cast<uint32_t>(rOut2 - dy2)));
    const int32_t rIn2 = rIn * rIn;
    if (dy2 >= rIn2) {
        out[0] = {cxLeft - dxOut, cxLeft + dxOut};
        out[1] = {cxRight - dxOut, cxRight + dxOut};
        return 2;
    }
    const int32_t dxIn = static_cast<int32_t>(steamiIsqrt(static_cast<uint32_t>(rIn2 - dy2)));
    out[0] = {cxLeft - dxOut, cxLeft - dxIn - 1};
    out[1] = {cxLeft + dxIn + 1, cxLeft + dxOut};
    out[2] = {cxRight - dxOut, cxRight - dxIn - 1};
    out[3] = {cxRight + dxIn + 1, cxRight + dxOut};
    return 4;
}

bool probeChipId(TwoWire& wire, uint8_t address, uint8_t reg, uint8_t& id) {
    wire.beginTransmission(address);
    wire.write(reg);
    if (wire.endTransmission(false) != 0) {
        return false;
    }
    if (wire.requestFrom(address, static_cast<size_t>(1)) != 1) {
        return false;
    }
    const int value = wire.read();
    if (value < 0) {
        return false;
    }
    id = static_cast<uint8_t>(value);
    return true;
}

SteamiRelease probeRelease(TwoWire& wire) {
    for (const Probe& p : kBootProbes) {
        uint8_t id = 0;
        if (!probeChipId(wire, p.address, p.reg, id)) {
            continue;
        }
        for (uint8_t i = 0; i < p.idCount; i++) {
            if (id == p.ids[i]) {
                return p.release;
            }
        }
    }
    return SteamiRelease::UNKNOWN;
}

void spiBeginWrite(SPIClass& spi, uint32_t rate, uint8_t dc, uint8_t cs, bool isData) {
    spi.beginTransaction(SPISettings(rate, MSBFIRST, SPI_MODE0));
    // On the STeaMi D/C is the internal SPI MISO pin: reclaim it as GPIO after beginTransaction().
    pinMode(dc, OUTPUT);
    digitalWrite(cs, HIGH);
    digitalWrite(dc, isData ? HIGH : LOW);
    digitalWrite(cs, LOW);
}

void spiEndWrite(SPIClass& spi, uint8_t cs) {
    digitalWrite(cs, HIGH);
    spi.endTransaction();
}

void spiWriteBytes(SPIClass& spi, const uint8_t* data, size_t len) {
#ifdef SPI_TRANSMITONLY
    const size_t maxChunk = 32768;
    while (len > 0) {
        const size_t n = len < maxChunk ? len : maxChunk;
        spi.transfer(const_cast<uint8_t*>(data), n, SPI_TRANSMITONLY);
        data += n;
        len -= n;
    }
#else
    uint8_t chunk[64];
    while (len > 0) {
        const size_t n = len < sizeof(chunk) ? len : sizeof(chunk);
        memcpy(chunk, data, n);
        spi.transfer(chunk, n);
        data += n;
        len -= n;
    }
#endif
}

// GC9A01 register init sequence, matching SteamiGC9A01.cpp.
// clang-format off
const uint8_t kGc9a01InitSequence[] = {
    GC9A01_CMD_INREGEN2, 0,
    0xEB, 1, 0x14,
    GC9A01_CMD_INREGEN1, 0,
    GC9A01_CMD_INREGEN2, 0,
    0xEB, 1, 0x14,
    0x84, 1, 0x40,
    0x85, 1, 0xFF,
    0x86, 1, 0xFF,
    0x87, 1, 0xFF,
    0x88, 1, 0x0A,
    0x89, 1, 0x21,
    0x8A, 1, 0x00,
    0x8B, 1, 0x80,
    0x8C, 1, 0x01,
    0x8D, 1, 0x01,
    0x8E, 1, 0xFF,
    0x8F, 1, 0xFF,
    GC9A01_CMD_DISP_FUNC_CTRL, 2, 0x00, 0x20,
    GC9A01_CMD_COLMOD, 1, GC9A01_COLMOD_RGB565,
    0x90, 4, 0x08, 0x08, 0x08, 0x08,
    0xBD, 1, 0x06,
    0xBC, 1, 0x00,
    0xFF, 3, 0x60, 0x01, 0x04,
    GC9A01_CMD_POWER2, 1, 0x13,
    GC9A01_CMD_POWER3, 1, 0x13,
    GC9A01_CMD_POWER4, 1, 0x22,
    0xBE, 1, 0x11,
    0xE1, 2, 0x10, 0x0E,
    0xDF, 3, 0x21, 0x0C, 0x02,
    GC9A01_CMD_GAMMA1, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,
    GC9A01_CMD_GAMMA2, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,
    GC9A01_CMD_GAMMA3, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,
    GC9A01_CMD_GAMMA4, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,
    0xED, 2, 0x1B, 0x0B,
    0xAE, 1, 0x77,
    0xCD, 1, 0x63,
    0x70, 9, 0x07, 0x07, 0x04, 0x0E, 0x0F, 0x09, 0x07, 0x08, 0x03,
    GC9A01_CMD_FRAME_RATE, 1, 0x34,
    0x62, 12, 0x18, 0x0D, 0x71, 0xED, 0x70, 0x70, 0x18, 0x0F, 0x71, 0xEF, 0x70, 0x70,
    0x63, 12, 0x18, 0x11, 0x71, 0xF1, 0x70, 0x70, 0x18, 0x13, 0x71, 0xF3, 0x70, 0x70,
    0x64, 7, 0x28, 0x29, 0xF1, 0x01, 0xF1, 0x00, 0x07,
    0x66, 10, 0x3C, 0x00, 0xCD, 0x67, 0x45, 0x45, 0x10, 0x00, 0x00, 0x00,
    0x67, 10, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x01, 0x54, 0x10, 0x32, 0x98,
    0x74, 7, 0x10, 0x85, 0x80, 0x00, 0x00, 0x4E, 0x00,
    0x98, 2, 0x3E, 0x07,
};
// clang-format on

void gc9a01Cmd(SPIClass& spi, uint8_t dc, uint8_t cs, uint8_t cmd, const uint8_t* params = nullptr,
               size_t len = 0) {
    spiBeginWrite(spi, kV1cSpiRate, dc, cs, false);
    spi.transfer(cmd);
    spiEndWrite(spi, cs);
    if (params != nullptr && len > 0) {
        spiBeginWrite(spi, kV1cSpiRate, dc, cs, true);
        spiWriteBytes(spi, params, len);
        spiEndWrite(spi, cs);
    }
}

void drawGc9a01(SPIClass& spi, uint8_t dc, uint8_t rst, uint8_t cs) {
    pinMode(cs, OUTPUT);
    digitalWrite(cs, HIGH);
    pinMode(dc, OUTPUT);
    digitalWrite(dc, HIGH);
    if (rst != GC9A01_PIN_NONE) {
        pinMode(rst, OUTPUT);
        digitalWrite(rst, HIGH);
        delay(kV1cResetPulseMs);
        digitalWrite(rst, LOW);
        delay(kV1cResetPulseMs);
        digitalWrite(rst, HIGH);
        delay(GC9A01_RESET_DELAY_MS);
    } else {
        gc9a01Cmd(spi, dc, cs, GC9A01_CMD_SWRESET);
        delay(GC9A01_RESET_DELAY_MS);
    }

    size_t i = 0;
    while (i + 1 < sizeof(kGc9a01InitSequence)) {
        const uint8_t cmd = kGc9a01InitSequence[i];
        const uint8_t len = kGc9a01InitSequence[i + 1];
        gc9a01Cmd(spi, dc, cs, cmd, len > 0 ? &kGc9a01InitSequence[i + 2] : nullptr, len);
        i += static_cast<size_t>(2) + len;
    }
    const uint8_t madctl = GC9A01_ORIENT_NORMAL;
    gc9a01Cmd(spi, dc, cs, GC9A01_CMD_MADCTL, &madctl, 1);
    gc9a01Cmd(spi, dc, cs, GC9A01_CMD_INVON);
    gc9a01Cmd(spi, dc, cs, GC9A01_CMD_SLPOUT);
    delay(GC9A01_SLEEP_DELAY_MS);

    const uint8_t colWin[4] = {0, 0, static_cast<uint8_t>((GC9A01_WIDTH - 1) >> 8),
                               static_cast<uint8_t>((GC9A01_WIDTH - 1) & 0xFFU)};
    const uint8_t rowWin[4] = {0, 0, static_cast<uint8_t>((GC9A01_HEIGHT - 1) >> 8),
                               static_cast<uint8_t>((GC9A01_HEIGHT - 1) & 0xFFU)};
    gc9a01Cmd(spi, dc, cs, GC9A01_CMD_CASET, colWin, sizeof(colWin));
    gc9a01Cmd(spi, dc, cs, GC9A01_CMD_RASET, rowWin, sizeof(rowWin));
    gc9a01Cmd(spi, dc, cs, GC9A01_CMD_RAMWR);

    uint8_t row[GC9A01_WIDTH * 2];
    memset(row, 0, sizeof(row));

    spiBeginWrite(spi, kV1cSpiRate, dc, cs, true);
    for (int32_t y = 0; y < GC9A01_HEIGHT; y++) {
        if (y >= kV1cYTop && y <= kV1cYBot) {
            memset(row, 0, sizeof(row));
            Span spans[4];
            const size_t count =
                eyeSpans(y, kV1cCy, kV1cROut, kV1cRIn, kV1cCxLeft, kV1cCxRight, spans);
            for (size_t s = 0; s < count; s++) {
                const int32_t start = spans[s].x0 < 0 ? 0 : spans[s].x0;
                const int32_t end = spans[s].x1 >= GC9A01_WIDTH ? GC9A01_WIDTH - 1 : spans[s].x1;
                for (int32_t x = start; x <= end; x++) {
                    const size_t idx = static_cast<size_t>(x) * 2;
                    row[idx] = kV1cYellowHi;
                    row[idx + 1] = kV1cYellowLo;
                }
            }
            spiWriteBytes(spi, row, sizeof(row));
            if (y == kV1cYBot) {
                memset(row, 0, sizeof(row));
            }
        } else {
            spiWriteBytes(spi, row, sizeof(row));
        }
    }
    spiEndWrite(spi, cs);

    gc9a01Cmd(spi, dc, cs, GC9A01_CMD_DISPON);
    delay(kV1cDisponDelayMs);
}

void ssd1327Cmd(SPIClass& spi, uint8_t dc, uint8_t cs, uint8_t cmd) {
    spiBeginWrite(spi, kV1abSpiRate, dc, cs, false);
    spi.transfer(cmd);
    spiEndWrite(spi, cs);
}

void drawSsd1327(SPIClass& spi, uint8_t dc, uint8_t rst, uint8_t cs) {
    pinMode(dc, OUTPUT);
    digitalWrite(dc, LOW);
    pinMode(cs, OUTPUT);
    digitalWrite(cs, HIGH);
    if (rst != 0xFFU) {
        pinMode(rst, OUTPUT);
        digitalWrite(rst, HIGH);
        digitalWrite(rst, LOW);
        delayMicroseconds(500);
        digitalWrite(rst, HIGH);
    }

    const uint8_t initCmds[] = {
        SET_COMMAND_LOCK,
        0x12,
        SET_DISP,
        SET_DISP_START_LINE,
        0x00,
        SET_DISP_OFFSET,
        0x00,
        SET_SEG_REMAP,
        0x51,
        SET_MUX_RATIO,
        static_cast<uint8_t>(kV1abHeight - 1),
        SET_FN_SELECT_A,
        0x01,
        SET_PHASE_LEN,
        0x51,
        SET_DISP_CLK_DIV,
        0x01,
        SET_PRECHARGE,
        0x08,
        SET_VCOM_DESEL,
        0x07,
        SET_SECOND_PRECHARGE,
        0x01,
        SET_FN_SELECT_B,
        0x62,
        SET_GRAYSCALE_LINEAR,
        SET_CONTRAST,
        0x7F,
        SET_DISP_MODE,
        SET_COL_ADDR,
        0,
        static_cast<uint8_t>((kV1abWidth / 2) - 1),
        SET_ROW_ADDR,
        0,
        static_cast<uint8_t>(kV1abHeight - 1),
        SET_SCROLL_DEACTIVATE,
    };
    for (uint8_t cmd : initCmds) {
        ssd1327Cmd(spi, dc, cs, cmd);
    }

    uint8_t row[kV1abWidth / 2];
    memset(row, 0, sizeof(row));

    for (int32_t y = 0; y < kV1abHeight; y++) {
        if (y >= kV1abYTop && y <= kV1abYBot) {
            memset(row, 0, sizeof(row));
            Span spans[4];
            const size_t count =
                eyeSpans(y, kV1abCy, kV1abROut, kV1abRIn, kV1abCxLeft, kV1abCxRight, spans);
            for (size_t s = 0; s < count; s++) {
                const int32_t start = spans[s].x0 < 0 ? 0 : spans[s].x0;
                const int32_t end = spans[s].x1 >= kV1abWidth ? kV1abWidth - 1 : spans[s].x1;
                for (int32_t x = start; x <= end; x++) {
                    const size_t byteIdx = static_cast<size_t>(x) >> 1U;
                    row[byteIdx] |= ((x & 1) != 0) ? 0x0FU : 0xF0U;
                }
            }
            spiBeginWrite(spi, kV1abSpiRate, dc, cs, true);
            spiWriteBytes(spi, row, sizeof(row));
            spiEndWrite(spi, cs);
            if (y == kV1abYBot) {
                memset(row, 0, sizeof(row));
            }
        } else {
            spiBeginWrite(spi, kV1abSpiRate, dc, cs, true);
            spiWriteBytes(spi, row, sizeof(row));
            spiEndWrite(spi, cs);
        }
    }

    ssd1327Cmd(spi, dc, cs, static_cast<uint8_t>(SET_DISP | 0x01U));
}

}  // namespace

void steamiDisableBootEyes() {
    gBootEyesDisabled = true;
}

bool steamiBootEyesDisabled() {
    return gBootEyesDisabled;
}

bool steamiShowIdleEyes(TwoWire& wire, SPIClass& spi, uint8_t dc, uint8_t rst, uint8_t cs,
                        SteamiRelease forced) {
    const SteamiRelease release = forced != SteamiRelease::UNKNOWN ? forced : probeRelease(wire);
    if (release == SteamiRelease::UNKNOWN) {
        return false;
    }
    spi.begin();
    if (release == SteamiRelease::V1C) {
        drawGc9a01(spi, dc, rst, cs);
    } else {
        drawSsd1327(spi, dc, rst, cs);
    }
    return true;
}

bool steamiShowIdleEyes() {
    static SPIClass spi(SPI_INT_MOSI, SPI_INT_MISO, SPI_INT_SCK);
    return steamiShowIdleEyes(Steami.wire(), spi, SPI_INT_MISO, RST_DISPLAY, CS_DISPLAY,
                              steamiForcedRelease());
}
