// SPDX-License-Identifier: GPL-3.0-or-later
#include "JacdacUartPort.h"

#include <Arduino.h>
#include <string.h>

#if defined(ARDUINO_ARCH_STM32) && defined(STM32WBxx) && defined(USART1) && \
    defined(HAL_DMA_MODULE_ENABLED) && !defined(UNIT_TEST)
#define STEAMI_JACDAC_HARDWARE 1
#endif

#ifdef STEAMI_JACDAC_HARDWARE

#include "JacdacBus.h"
#include "SteamiJacdac_const.h"
#include "timer.h"

namespace {

constexpr uint32_t TX_PIN = GPIO_PIN_6;  // PB6, JACDAC_DATA_TX
constexpr uint32_t RX_PIN = GPIO_PIN_7;  // PB7, JACDAC_DATA_RX
constexpr uint32_t TX_MODER_SHIFT = 12;  // 2 bits per pin
constexpr uint32_t MODER_MASK = 3U;
constexpr uint32_t MODER_OUTPUT = 1U;
constexpr uint32_t MODER_ALTERNATE = 2U;
constexpr uint32_t BAUD = 1000000;
constexpr uint32_t TX_BIT = 1U << 6;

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
    USART1->CR3 = USART_CR3_DMAR | USART_CR3_OVRDIS;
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
    _tail = 0;
    (void)HAL_DMA_Start_IT(&dmaHandle, reinterpret_cast<uint32_t>(&USART1->RDR),
                           reinterpret_cast<uint32_t>(ring), JACDAC_DMA_RING);
}

size_t JacdacUartPort::read(uint8_t* out, size_t cap) {
    clearErrors();
    const uint16_t head =
        static_cast<uint16_t>(JACDAC_DMA_RING - __HAL_DMA_GET_COUNTER(&dmaHandle)) %
        JACDAC_DMA_RING;
    size_t n = 0;
    while (_tail != head && n < cap) {
        out[n++] = ring[_tail];
        _tail = static_cast<uint16_t>((_tail + 1) % JACDAC_DMA_RING);
    }
    return n;
}

bool JacdacUartPort::receiving() {
    return (USART1->ISR & USART_ISR_BUSY) != 0;
}

namespace {

void sendBytes(const uint8_t* frame, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        while ((USART1->ISR & USART_ISR_TXE) == 0) {
        }
        USART1->TDR = frame[i];
    }
    while ((USART1->ISR & USART_ISR_TC) == 0) {
    }
}

// While it lives, tone() is the only interrupt that runs: it toggles the pin of the buzzer from
// the interrupt of its timer, and an edge that waits for the end of a frame (243 us for a read)
// is heard as a click. Its interrupt takes a few microseconds, less than the byte (10 us) the
// USART holds ready, so the bytes still follow each other. Built and destroyed with the
// interrupts off.
class OnlyTone {
   public:
    OnlyTone() : _basepri(__get_BASEPRI()) {
#ifdef TIMER_TONE
        _irq = getTimerUpIrq(TIMER_TONE);
        _priority = NVIC_GetPriority(_irq);
        NVIC_SetPriority(_irq, 0);
#endif
        __set_BASEPRI(1U << (8U - __NVIC_PRIO_BITS));  // holds back the priorities 1 to 15
    }
    ~OnlyTone() {
        __set_BASEPRI(_basepri);
#ifdef TIMER_TONE
        NVIC_SetPriority(_irq, _priority);
#endif
    }
    OnlyTone(const OnlyTone&) = delete;
    OnlyTone& operator=(const OnlyTone&) = delete;

   private:
    uint32_t _basepri;
#ifdef TIMER_TONE
    IRQn_Type _irq;
    uint32_t _priority;
#endif
};

}  // namespace

void JacdacUartPort::send(const uint8_t* frame, size_t n) {
    noInterrupts();
    GPIOB->OTYPER &= ~TX_BIT;  // push-pull while sending
    lowFor(JACDAC_BREAK_US);
    {
        OnlyTone guard;
        interrupts();
        delayMicroseconds(JACDAC_GAP_US);
        sendBytes(frame, n);
        noInterrupts();
    }
    lowFor(JACDAC_FINAL_BREAK_US);  // end of frame for the STM32 receivers of the modules
    GPIOB->OTYPER |= TX_BIT;
    interrupts();
}

void JacdacUartPort::sendFromIsr(const uint8_t* frame, size_t n) {
    // Interrupts are off for the two breaks only, 12 us each: their length matters, and a
    // byte of the serial port lasts 87 us at 115200 baud.
    noInterrupts();
    GPIOB->OTYPER &= ~TX_BIT;
    lowFor(JACDAC_BREAK_US);
    interrupts();
    delayMicroseconds(JACDAC_GAP_US);
    sendBytes(frame, n);
    noInterrupts();
    lowFor(JACDAC_FINAL_BREAK_US);
    GPIOB->OTYPER |= TX_BIT;
    interrupts();
}

void JacdacUartPort::boardId(uint8_t id[JACDAC_ID_SIZE]) {
    memcpy(id, reinterpret_cast<const void*>(UID_BASE), JACDAC_ID_SIZE);  // as in MicroPython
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

#else  // no board: the native tests attach a fake line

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
void JacdacUartPort::handleTick() {}

JacdacPort* jacdacDefaultPort() {
    return nullptr;
}

#endif
