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

void JacdacUartPort::begin() {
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
    gpio.Pin = RX_PIN;
    gpio.Mode = GPIO_MODE_AF_PP;
    HAL_GPIO_Init(GPIOB, &gpio);

    // 8N1, 16x oversampling, no interrupt from the USART: the DMA takes every byte, a break
    // (framing error) or an overrun never stops it.
    USART1->CR1 = 0;
    const uint32_t clock = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_USART1);
    USART1->BRR = (clock + BAUD / 2) / BAUD;
    USART1->CR2 = 0;
    USART1->CR3 = USART_CR3_DMAR | USART_CR3_DMAT | USART_CR3_OVRDIS;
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
    interrupts();
    delayMicroseconds(JACDAC_GAP_US);
    // The DMA feeds the USART: an interrupt during the frame leaves no gap between two bytes.
    DMA1_Channel3->CCR = DMA_CCR_DIR | DMA_CCR_MINC | DMA_CCR_PL_1 | DMA_CCR_TCIE | DMA_CCR_EN;
    const uint32_t t0 = micros();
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
    send(frame, n);
}

void JacdacUartPort::boardId(uint8_t id[JACDAC_ID_SIZE]) {
    uint8_t uid[STEAMI_UNIQUE_ID_SIZE];
    steamiUniqueId(uid);
    memcpy(id, uid, JACDAC_ID_SIZE);  // the first 8 bytes, as in MicroPython
}

void JacdacUartPort::handleDmaInterrupt() {
    HAL_DMA_IRQHandler(&dmaHandle);
    Jacdac.announceFromIsr();
}

void JacdacUartPort::handleTick() {
    if (Jacdac.announceDue()) {
        NVIC_SetPendingIRQ(DMA1_Channel2_IRQn);  // sent there, at the lowest priority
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

__attribute__((weak)) JacdacPort* jacdacDefaultPort() {
    return nullptr;
}

#endif
