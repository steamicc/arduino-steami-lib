// SPDX-License-Identifier: GPL-3.0-or-later
#include "JacdacUartPort.h"

#include <Arduino.h>
#include <SteamiPlatform.h>
#include <string.h>

#if defined(STEAMI_TARGET_STM32) && defined(STM32WBxx) && defined(USART1) && \
    defined(HAL_DMA_MODULE_ENABLED)
#define STEAMI_JACDAC_HARDWARE 1
#endif

#ifdef STEAMI_JACDAC_HARDWARE

#include "JacdacBridge.h"
#include "JacdacBus.h"
#include "JacdacQuiet.h"
#include "JacdacRing.h"
#include "SteamiJacdac_const.h"

namespace {

constexpr uint32_t TX_PIN = GPIO_PIN_6;  // PB6, JACDAC_DATA_TX
constexpr uint32_t RX_PIN = GPIO_PIN_7;  // PB7, JACDAC_DATA_RX
constexpr uint32_t TX_MODER_SHIFT = 12;  // 2 bits per pin
constexpr uint32_t MODER_MASK = 3U;
constexpr uint32_t MODER_OUTPUT = 1U;
constexpr uint32_t MODER_ALTERNATE = 2U;
constexpr uint32_t BAUD = 1000000;
constexpr uint32_t TX_BIT = 1U << 6;
constexpr uint32_t BYTE_US = 10;  // 10 bits at 1 Mbaud
constexpr uint32_t SEND_MARGIN_US = 1000;

DMA_HandleTypeDef dmaHandle;
uint8_t ring[JACDAC_DMA_RING];

void onDma(DMA_HandleTypeDef* /*dma*/) {
    Jacdac.pollFromIsr();
}

// micros() for the two ends of the start gap. The one of the core is 1 ms late where the system
// tick wrapped and its interrupt has not run yet: at the end of the start pulse, interrupts off
// (about 13 frames in 1000), or in an interrupt. That would look like a stretched gap.
uint32_t gapMicros() {
    uint32_t ms;
    uint32_t value;
    bool pending;
    do {  // again when the tick interrupt ran in between
        ms = HAL_GetTick();
        value = SysTick->VAL;
        pending = (SCB->ICSR & SCB_ICSR_PENDSTSET_Msk) != 0;
    } while (ms != HAL_GetTick());
    if (pending) {
        value = SysTick->VAL;  // read after the wrap for sure
    }
    return jacdacTickMicros(ms, value, SysTick->LOAD, pending);
}

// PB6 driven low by the GPIO for `us` microseconds, then back to the USART.
void lowFor(uint32_t us) {
    GPIOB->BSRR = TX_BIT << 16;
    GPIOB->MODER =
        (GPIOB->MODER & ~(MODER_MASK << TX_MODER_SHIFT)) | (MODER_OUTPUT << TX_MODER_SHIFT);
    delayMicroseconds(us);
    GPIOB->BSRR = TX_BIT;
    GPIOB->MODER =
        (GPIOB->MODER & ~(MODER_MASK << TX_MODER_SHIFT)) | (MODER_ALTERNATE << TX_MODER_SHIFT);
}

void clearErrors() {
    USART1->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF;
}

}  // namespace

#ifndef STEAMI_JACDAC_NO_USB_BRIDGE

// End of the shared memory that the linker script fills, on the scripts that have one.
extern "C" uint8_t _eMB_MEM2 __attribute__((weak));

namespace {

// The word where the page finds the address of the buffer: the last one of the 10 KB of SRAM2A
// open to the program. The same in every firmware of the board.
constexpr uint32_t BRIDGE_ADDRESS_WORD = 0x200327FC;
// While a page reads, the ring is emptied every few milliseconds: the buffer holds 10 frames, and
// a sketch in a long delay() would give it more at once.
constexpr uint32_t BRIDGE_POLL_MS = 5;
// A page that has taken nothing for this long is gone: modules speak every 500 ms.
constexpr uint32_t BRIDGE_GONE_MS = 2000;

// In SRAM2A, with the tables of the radio: no RAM taken from the sketch.
JacdacBridge bridge __attribute__((section("MB_MEM1"), aligned(4)));
bool bridgeStarted = false;
volatile bool bridgeRead = false;
volatile uint32_t bridgeReadAt = 0;

void beginBridge() {
    if (reinterpret_cast<uint32_t>(&_eMB_MEM2) > BRIDGE_ADDRESS_WORD) {
        return;  // the word is taken
    }
    HAL_NVIC_DisableIRQ(LCD_IRQn);
    bridge.begin(LCD_IRQn);
    bridgeRead = false;
    *reinterpret_cast<volatile uint32_t*>(BRIDGE_ADDRESS_WORD) =
        reinterpret_cast<uint32_t>(&bridge);
    DBGMCU->CR |= DBGMCU_CR_DBG_SLEEP;  // the probe reads the RAM while the core sleeps too
    HAL_NVIC_SetPriority(LCD_IRQn, JACDAC_DMA_IRQ_PRIORITY, 0);
    HAL_NVIC_ClearPendingIRQ(LCD_IRQn);
    HAL_NVIC_EnableIRQ(LCD_IRQn);
    bridgeStarted = true;
}

bool pageListens() {
    return bridgeRead && HAL_GetTick() - bridgeReadAt < BRIDGE_GONE_MS;
}

}  // namespace

void JacdacUartPort::heard(const uint8_t* frame, size_t n) {
    if (!bridgeStarted) {
        return;
    }
    HAL_NVIC_DisableIRQ(LCD_IRQn);  // the only other user of the buffer
    bridge.log(frame, n);
    HAL_NVIC_EnableIRQ(LCD_IRQn);
}

void JacdacUartPort::handleBridgeInterrupt() {
    bridgeReadAt = HAL_GetTick();
    bridgeRead = true;
    bridge.next();
}

extern "C" void LCD_IRQHandler(void) {
    JacdacUartPort::handleBridgeInterrupt();
}

#else

namespace {
constexpr uint32_t BRIDGE_POLL_MS = 1;
void beginBridge() {}
bool pageListens() {
    return false;
}
}  // namespace

void JacdacUartPort::heard(const uint8_t* /*frame*/, size_t /*n*/) {}
void JacdacUartPort::handleBridgeInterrupt() {}

#endif

void JacdacUartPort::begin() {
    beginBridge();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_USART1_CLK_ENABLE();
    __HAL_RCC_DMAMUX1_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {};
    gpio.Pin = TX_PIN;
    gpio.Mode = GPIO_MODE_AF_OD;  // open drain at rest: the line is shared
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART1;
    HAL_GPIO_Init(GPIOB, &gpio);
    // PB7 is tied to PB6 on the board. The USART listens through PB6 (single-wire mode below):
    // PB7 is only read as a pin, to see the start pulse of a module.
    gpio.Pin = RX_PIN;
    gpio.Mode = GPIO_MODE_INPUT;
    HAL_GPIO_Init(GPIOB, &gpio);

    // 8N1, 16x oversampling, no interrupt from the USART: the DMA takes every byte, a break
    // (framing error) or an overrun never stops it.
    USART1->CR1 = 0;
    const uint32_t clock = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_USART1);
    USART1->BRR = (clock + BAUD / 2) / BAUD;
    USART1->CR2 = 0;
    // Single-wire half-duplex: the USART itself releases PB6 whenever it sends nothing, also
    // while the pin is push-pull. A sketch held in an interrupt handler at the end of a frame
    // then never leaves the line driven high against a module (measured on the board,
    // 2026-12-28: released less than 55 us after the last bit).
    USART1->CR3 = USART_CR3_DMAR | USART_CR3_DMAT | USART_CR3_OVRDIS | USART_CR3_HDSEL;
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
    clearErrors();

    dmaHandle.Instance = DMA1_Channel2;  // channel 1 belongs to the microphone (SAI1)
    dmaHandle.Init.Request = DMA_REQUEST_USART1_RX;
    dmaHandle.Init.Direction = DMA_PERIPH_TO_MEMORY;
    dmaHandle.Init.PeriphInc = DMA_PINC_DISABLE;
    dmaHandle.Init.MemInc = DMA_MINC_ENABLE;
    dmaHandle.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    dmaHandle.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
    dmaHandle.Init.Mode = DMA_CIRCULAR;
    dmaHandle.Init.Priority = DMA_PRIORITY_HIGH;
    (void)HAL_DMA_DeInit(&dmaHandle);
    if (HAL_DMA_Init(&dmaHandle) != HAL_OK) {
        return;
    }
    dmaHandle.XferHalfCpltCallback = onDma;
    dmaHandle.XferCpltCallback = onDma;
    HAL_NVIC_SetPriority(DMA1_Channel2_IRQn, JACDAC_DMA_IRQ_PRIORITY, 0);
    HAL_NVIC_EnableIRQ(DMA1_Channel2_IRQn);
    // Transmission by channel 3. Its interrupt only arms the break that ends a frame, in less
    // than a microsecond, at the top priority: no other handler may delay the end of a frame.
    DMA1_Channel3->CCR = 0;
    DMAMUX1_Channel2->CCR = DMA_REQUEST_USART1_TX;  // DMAMUX channel 2 is DMA1 channel 3
    HAL_NVIC_SetPriority(DMA1_Channel3_IRQn, JACDAC_SEND_IRQ_PRIORITY, 0);
#ifndef STEAMI_JACDAC_NO_DMA_IRQ_HANDLER
    // Only with the handler of this file: without one, the interrupt would end in the default
    // handler of the core, which never returns.
    HAL_NVIC_EnableIRQ(DMA1_Channel3_IRQn);
#endif
    _tail = 0;
    (void)HAL_DMA_Start_IT(&dmaHandle, reinterpret_cast<uint32_t>(&USART1->RDR),
                           reinterpret_cast<uint32_t>(ring), JACDAC_DMA_RING);
}

size_t JacdacUartPort::read(uint8_t* out, size_t cap) {
    clearErrors();
    return jacdacRingRead(ring, JACDAC_DMA_RING, __HAL_DMA_GET_COUNTER(&dmaHandle), _tail, out,
                          cap);
}

namespace {

// The line as jacdacLineQuiet() looks at it. PB7 is read as a pin too: the start pulse of a
// module is too short for the USART to call it a byte in progress.
struct LineProbe {
    static uint32_t now() { return micros(); }
    static bool low() { return (GPIOB->IDR & RX_PIN) == 0 || (USART1->ISR & USART_ISR_BUSY) != 0; }
    static size_t received() { return __HAL_DMA_GET_COUNTER(&dmaHandle); }
};

}  // namespace

bool JacdacUartPort::receiving() {
    if ((USART1->ISR & USART_ISR_BUSY) != 0) {
        return true;
    }
    if (JACDAC_QUIET_US == 0) {
        return false;
    }
    // Interrupts stay on during the window: nothing is added to what delays the edges of tone().
    LineProbe line;
    return !jacdacLineQuiet(line, JACDAC_QUIET_US);
}

namespace {

const uint32_t BREAK_REQUEST = USART_RQR_SBKRQ;
volatile bool breakArmed = false;

// The DMA has handed the last byte of a frame to the USART, which still sends the byte before.
// The channel is armed again to write the break request of the USART in place of a byte: the
// DMA writes it when the last byte moves to the shift register, so the break follows its stop
// bit whatever the program is doing. The USART never takes that request back, so this second
// transfer is never reported as complete: send() stops the channel.
void armBreak() {
    DMA1_Channel3->CCR = 0;
    DMA1->IFCR = DMA_IFCR_CGIF3;
    DMA1_Channel3->CPAR = reinterpret_cast<uint32_t>(&USART1->RQR);
    DMA1_Channel3->CMAR = reinterpret_cast<uint32_t>(&BREAK_REQUEST);
    DMA1_Channel3->CNDTR = 1;
    DMA1_Channel3->CCR =
        DMA_CCR_DIR | DMA_CCR_PSIZE_1 | DMA_CCR_MSIZE_1 | DMA_CCR_PL_1 | DMA_CCR_EN;
    breakArmed = true;
}

}  // namespace

void JacdacUartPort::handleSendInterrupt() {
    if (!breakArmed && (DMA1->ISR & DMA_ISR_TCIF3) != 0) {
        armBreak();
    }
}

void JacdacUartPort::send(const uint8_t* frame, size_t n) {
    // The time limit only matters if the sketch has taken the DMA channel: without it, the
    // board would hang.
    const uint32_t limit = SEND_MARGIN_US + n * 2 * BYTE_US;
    DMA1_Channel3->CCR = 0;
    DMA1->IFCR = DMA_IFCR_CGIF3;
    DMA1_Channel3->CPAR = reinterpret_cast<uint32_t>(&USART1->TDR);
    DMA1_Channel3->CMAR = reinterpret_cast<uint32_t>(frame);
    DMA1_Channel3->CNDTR = n;
    USART1->ICR = USART_ICR_TCCF;
    breakArmed = false;
    __DSB();  // the frame is in memory before the DMA reads it
    // Interrupts are off for the start pulse only, about 12 us: its length matters. For longer,
    // they would delay the edges of tone(): heard as noise in the note from 20 us on.
    noInterrupts();
    GPIOB->OTYPER &= ~TX_BIT;  // push-pull while sending
    lowFor(JACDAC_BREAK_US);
    const uint32_t pulseEnd = gapMicros();  // interrupts are off: micros() may be 1 ms late
    interrupts();
    // An interrupt of the sketch that runs here stretches the gap (up to 210 us seen), and real
    // modules then ignore the frame. Interrupts stay on all the same, for tone(): the gap is
    // measured instead, and the bus sends a read or a register write again (stretched()).
    delayMicroseconds(JACDAC_GAP_US);
    // The DMA feeds the USART: an interrupt during the frame leaves no gap between two bytes.
    DMA1_Channel3->CCR = DMA_CCR_DIR | DMA_CCR_MINC | DMA_CCR_PL_1 | DMA_CCR_TCIE | DMA_CCR_EN;
    const uint32_t t0 = micros();
    _stretched = jacdacGapStretched(pulseEnd, gapMicros());
    // The interrupt of the channel arms the break, at the top priority. Where it does not run
    // (called from an interrupt of that priority or with interrupts off, interrupt left off by
    // STEAMI_JACDAC_NO_DMA_IRQ_HANDLER), this loop does it.
    while (!breakArmed && micros() - t0 < limit) {
        noInterrupts();
        handleSendInterrupt();
        interrupts();
    }
    if (!breakArmed) {  // the DMA never ended: the end pulse by hand
        DMA1_Channel3->CCR = 0;
        noInterrupts();
        lowFor(JACDAC_FINAL_BREAK_US);
        GPIOB->OTYPER |= TX_BIT;
        interrupts();
        return;
    }
    // The break request is written when the last byte starts. The line is released while the
    // break holds it low: its slow rise gives the pulse its 12 us. Seen too late (an interrupt
    // ran meanwhile), the break of 10 us is over and the line is released at once. The break
    // ends at most three bytes after it was armed: no need to wait for longer.
    const uint32_t armed = micros();
    while ((USART1->ISR & (USART_ISR_SBKF | USART_ISR_TC)) == 0 &&
           micros() - armed < JACDAC_END_WAIT_US) {
    }
    if ((USART1->ISR & USART_ISR_SBKF) != 0) {
        delayMicroseconds(JACDAC_LAST_BYTE_US);
    }
    GPIOB->OTYPER |= TX_BIT;
    DMA1_Channel3->CCR = 0;
}

void JacdacUartPort::sendFromIsr(const uint8_t* frame, size_t n) {
    // Measures its start gap as well: stretched() tells about the last frame, whoever sent it.
    // The bus is not misled: it sends nothing from an interrupt while a get or a set is running.
    send(frame, n);
}

void JacdacUartPort::boardId(uint8_t id[JACDAC_ID_SIZE]) {
    uint8_t uid[STEAMI_UNIQUE_ID_SIZE];
    steamiUniqueId(uid);
    memcpy(id, uid, JACDAC_ID_SIZE);  // the first 8 bytes, as in MicroPython
}

void JacdacUartPort::handleDmaInterrupt() {
    HAL_DMA_IRQHandler(&dmaHandle);
    Jacdac.tickFromIsr();  // reads the line too: what a listening page needs
}

void JacdacUartPort::handleTick() {
    // All done there, at the lowest priority.
    if (Jacdac.announceDue() || Jacdac.replayDue() ||
        (pageListens() && HAL_GetTick() % BRIDGE_POLL_MS == 0)) {
        NVIC_SetPendingIRQ(DMA1_Channel2_IRQn);
    }
}

// Every object of the library is linked into every sketch (arduino-cli links library archives
// with --whole-archive), so this handler is always there.
#ifndef STEAMI_JACDAC_NO_DMA_IRQ_HANDLER
extern "C" void DMA1_Channel2_IRQHandler(void) {
    JacdacUartPort::handleDmaInterrupt();
}

extern "C" void DMA1_Channel3_IRQHandler(void) {
    JacdacUartPort::handleSendInterrupt();
}
#endif

#ifndef STEAMI_JACDAC_NO_SYSTICK_CALLBACK
extern "C" void HAL_SYSTICK_Callback(void) {
    JacdacUartPort::handleTick();
}
#endif

JacdacPort* jacdacDefaultPort() {
    static JacdacUartPort port;
    return &port;
}

#else  // no board: a native test or a simulator brings its own line

void JacdacUartPort::begin() {}
size_t JacdacUartPort::read(uint8_t* /*out*/, size_t /*cap*/) {
    return 0;
}
void JacdacUartPort::send(const uint8_t* /*frame*/, size_t /*n*/) {}
void JacdacUartPort::sendFromIsr(const uint8_t* /*frame*/, size_t /*n*/) {}
void JacdacUartPort::boardId(uint8_t id[JACDAC_ID_SIZE]) {
    memset(id, 0, JACDAC_ID_SIZE);
}
bool JacdacUartPort::receiving() {
    return false;
}
void JacdacUartPort::handleDmaInterrupt() {}
void JacdacUartPort::handleSendInterrupt() {}
void JacdacUartPort::handleTick() {}
void JacdacUartPort::heard(const uint8_t* /*frame*/, size_t /*n*/) {}
void JacdacUartPort::handleBridgeInterrupt() {}

__attribute__((weak)) JacdacPort* jacdacDefaultPort() {
    return nullptr;
}

#endif
