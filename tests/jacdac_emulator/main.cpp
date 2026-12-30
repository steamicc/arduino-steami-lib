// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac module emulator for a bench board: plugs fake Jacdac modules on the line of this
// board, driven by text commands on the serial port (115200 baud). See README.md.

#include <Arduino.h>
#include <SteamiJacdac.h>

#include <string>

#include "EmulatorCore.h"
#include "EmulatorPort.h"
#include "FrameScanner.h"
#include "LineDecoder.h"
#include "LineRuns.h"
#include "LineSampler.h"
#include "LineTrace.h"
#include "PhysicalCheck.h"
#include "lock_resource.h"

namespace {

constexpr uint32_t QUIET_MS = 2;  // no answer, announce or event goes out sooner after a byte
constexpr size_t READ_MAX = 256;  // characters read from Serial in one turn
constexpr size_t PORT_CHUNK = 64;
constexpr uint8_t READ_BACK_TRIES = 4;  // looks at the line for the frame just sent, 100 us apart
// The line is free. The silence after a start pulse is 89 us at most in the specification, but an
// interrupt of the board stretches it: up to about 215 us in frame_shape_under_interrupts.
constexpr uint32_t LINE_QUIET_US = 250;
constexpr uint32_t LINE_FREE_MS = 5;  // longest wait for a free line before a frame

// The sampler as the physical check drives it.
class SamplerControl : public LineControl {
   public:
    bool start() override { return sampler.begin(); }
    void stop() override { sampler.end(); }
    uint64_t lostSamples() override { return sampler.lostSamples(); }
    LineSampler sampler;
};

EmulatorPort port;
Emulator emulator;
SamplerControl line;
PhysicalCheck physical(emulator, line);
RunExtractor extractor;
LineDecoder decoder;
LineTrace trace;
std::vector<Run> runs;
std::vector<FrameShape> shapes;
FrameScanner scanner;
LineReader reader;
Output output;
uint32_t lastRx = 0;

// Concurrency: the DMA interrupt only fills the sampler's ring and run queue (drain() masks it
// while it copies). Every call into `physical` (shapes, frame through the scanner, poll and the
// `physical` command) runs from loop context only, loop() and waitLineFree(), never an ISR.

// Moves what the sampler saw to the check, before the port is read: the shapes reach it first, so
// that the frames find their verdict. Nothing to do while the check is off.
void measureLine() {
    static bool wasOn = false;
    const bool isOn = physical.on();
    if (isOn && !wasOn) {  // just switched on: the sampler starts afresh
        extractor.reset();
        decoder.reset();
    }
    wasOn = isOn;
    if (!isOn) {
        return;
    }
    runs.clear();
    shapes.clear();
    line.sampler.drain(extractor, runs);
    // The run in progress tells the decoder how long the line has been quiet since the last edge.
    Run open;
    const bool hasOpen = extractor.openRun(open);
    decoder.feed(runs.data(), runs.size(), shapes, hasOpen ? &open : nullptr);
    physical.shapes(shapes, millis());
}

// Waits before EACH frame until the line has been high for LINE_QUIET_US, longer than any silence
// inside a frame, draining the port into the scanner meanwhile. The frame has to leave right after:
// a frame of the board that starts in between is lost with ours
// (https://github.com/steamicc/arduino-steami-lib/issues/832). So the interrupt of the sampler is
// held back on return, until the caller releases it: it could run between the last look at the
// line and the frame, or in the middle of the frame. A line that stays busy for LINE_FREE_MS (more
// than the longest frame) does not hold the frame any longer.
// Safe while due() is iterated: receive() only appends to the answers, never to the vector that
// due() returned.
void waitLineFree() {
    const uint32_t start = millis();
    bool free = false;
    while (!free) {
        uint8_t chunk[PORT_CHUNK];
        size_t n;
        const bool last = millis() - start >= LINE_FREE_MS;
        measureLine();
        while ((n = port.read(chunk, sizeof(chunk))) > 0) {
            scanner.feed(chunk, n, physical, millis());
            lastRx = millis();
        }
        line.sampler.hold();
        free = port.quiet(LINE_QUIET_US) || last;
    }
}

void sendDue(uint32_t now) {
    uint8_t frame[256];  // 12 byte header (CRC included), 240 byte payload at most: 252 bytes
    for (const DuePacket& p : emulator.due(now)) {
        const size_t n =
            jacdacPackFrame(frame, sizeof(frame), p.id.data(), 0x00, p.index, p.command,
                            p.payload.data(), static_cast<uint8_t>(p.payload.size()));
        if (n > 0) {
            physical.sending(frame, n);  // before the wait: nothing between it and the frame
            waitLineFree();
            port.send(frame, n);
            line.sampler.release();
            // Read back at once, then for as long as the decoder may wait for an end pulse.
            for (uint8_t k = 0; physical.on() && k < READ_BACK_TRIES; k++) {
                measureLine();
                if (physical.seen()) {
                    break;
                }
                delayMicroseconds(JACDAC_BUSY_WAIT_US);
            }
            physical.sent();
        }
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    emulator.attachPhysical(&physical);
    decoder.attachTrace(&trace);
    physical.attachTrace(&trace);
    port.begin();  // the library bus is never started: its DMA handler returns at once
    Serial.printf("READY {\"protocol\": %d}\r\n", PROTOCOL);
    lastRx = millis();
}

void loop() {
    // The line first: bytes that arrive are scanned, and the time of the last one is kept.
    uint8_t chunk[PORT_CHUNK];
    size_t n;
    measureLine();
    while ((n = port.read(chunk, sizeof(chunk))) > 0) {
        scanner.feed(chunk, n, physical, millis());
        lastRx = millis();
    }
    physical.poll(millis());
    const uint32_t now = millis();
    if (!port.receiving() && static_cast<int32_t>(now - lastRx - QUIET_MS) >= 0) {
        sendDue(now);
    }

    char text[READ_MAX];
    size_t count = 0;
    while (count < READ_MAX && Serial.available() > 0) {
        const int c = Serial.read();
        if (c < 0) {
            break;
        }
        text[count++] = (c < 0x80) ? static_cast<char>(c) : '?';
    }
    if (count > 0) {
        for (const std::string& line : reader.feed(text, count)) {
            output.put(emulator.execute(line, millis()));
        }
    }
    // Only what the serial buffer takes at once: a write that waits would keep the modules silent.
    if (output.waiting() && Serial.availableForWrite() >= static_cast<int>(OUTPUT_PIECE)) {
        const std::string piece = output.piece();
        Serial.write(piece.data(), piece.size());
    }
}

// The emulator board runs at 64 MHz from the PLL (HSI16 / 2 * 16 / 2), the clock that
// https://github.com/stm32duino/Arduino_Core_STM32/pull/3126 selects; the variant's WEAK version
// keeps HSE at 32 MHz. The 4 MHz line sampler loses samples at 32 MHz. This board only: the
// library is unchanged.
#include "lock_resource.h"
extern "C" void SystemClock_Config(void) {
    RCC_OscInitTypeDef osc = {};
    RCC_ClkInitTypeDef clk = {};
    RCC_PeriphCLKInitTypeDef per = {};
    hsem_lock(CFG_HW_RCC_SEMID, HSEM_LOCK_DEFAULT_RETRY);
    __HAL_RCC_LSEDRIVE_CONFIG(RCC_LSEDRIVE_LOW);
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
    hsem_lock(CFG_HW_CLK48_CONFIG_SEMID, HSEM_LOCK_DEFAULT_RETRY);
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSI | RCC_OSCILLATORTYPE_HSI48 |
                         RCC_OSCILLATORTYPE_HSE | RCC_OSCILLATORTYPE_LSE;
    osc.HSEState = RCC_HSE_ON;
    osc.LSEState = RCC_LSE_ON;
    osc.HSIState = RCC_HSI_ON;
    osc.HSI48State = RCC_HSI48_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSI;
    osc.PLL.PLLM = RCC_PLLM_DIV2;
    osc.PLL.PLLN = 16;
    osc.PLL.PLLP = RCC_PLLP_DIV2;
    osc.PLL.PLLR = RCC_PLLR_DIV2;
    osc.PLL.PLLQ = RCC_PLLQ_DIV2;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) {
        Error_Handler();
    }
    clk.ClockType = RCC_CLOCKTYPE_HCLK4 | RCC_CLOCKTYPE_HCLK2 | RCC_CLOCKTYPE_HCLK |
                    RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV1;
    clk.APB2CLKDivider = RCC_HCLK_DIV1;
    clk.AHBCLK2Divider = RCC_SYSCLK_DIV2;
    clk.AHBCLK4Divider = RCC_SYSCLK_DIV1;
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_3) != HAL_OK) {
        Error_Handler();
    }
    per.PeriphClockSelection = RCC_PERIPHCLK_SMPS | RCC_PERIPHCLK_RFWAKEUP | RCC_PERIPHCLK_RNG |
                               RCC_PERIPHCLK_USB | RCC_PERIPHCLK_LPUART1;
    per.Lpuart1ClockSelection = RCC_LPUART1CLKSOURCE_HSI;
    per.UsbClockSelection = RCC_USBCLKSOURCE_HSI48;
    per.RngClockSelection = RCC_RNGCLKSOURCE_HSI48;
    per.RFWakeUpClockSelection = RCC_RFWKPCLKSOURCE_LSE;
    per.SmpsClockSelection = RCC_SMPSCLKSOURCE_HSE;
    per.SmpsDivSelection = RCC_SMPSCLKDIV_RANGE1;
    if (HAL_RCCEx_PeriphCLKConfig(&per) != HAL_OK) {
        Error_Handler();
    }
    LL_PWR_SMPS_SetStartupCurrent(LL_PWR_SMPS_STARTUP_CURRENT_80MA);
    LL_PWR_SMPS_SetOutputVoltageLevel(LL_PWR_SMPS_OUTPUT_VOLTAGE_1V40);
    LL_PWR_SMPS_Enable();
    LL_RCC_SetClkAfterWakeFromStop(LL_RCC_STOP_WAKEUPCLOCK_HSI);
    hsem_unlock(CFG_HW_RCC_SEMID);
}
