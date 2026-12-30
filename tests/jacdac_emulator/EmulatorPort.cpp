// SPDX-License-Identifier: GPL-3.0-or-later
#include "EmulatorPort.h"

#include <Arduino.h>

#include "SteamiJacdac_const.h"

namespace {

constexpr uint32_t TX_MODER_SHIFT = 12;  // PB6, 2 bits per pin
constexpr uint32_t MODER_MASK = 3U;
constexpr uint32_t MODER_OUTPUT = 1U;
constexpr uint32_t MODER_ALTERNATE = 2U;
constexpr uint32_t TX_BIT = 1U << 6;
constexpr uint32_t RX_BIT = 1U << 7;  // PB7

// Same as lowFor() of JacdacUartPort.cpp (private to that file): PB6 driven low by the GPIO
// for `us` microseconds, then back to the USART.
void lowFor(uint32_t us) {
    GPIOB->BSRR = TX_BIT << 16;
    GPIOB->MODER =
        (GPIOB->MODER & ~(MODER_MASK << TX_MODER_SHIFT)) | (MODER_OUTPUT << TX_MODER_SHIFT);
    delayMicroseconds(us);
    GPIOB->BSRR = TX_BIT;
    GPIOB->MODER =
        (GPIOB->MODER & ~(MODER_MASK << TX_MODER_SHIFT)) | (MODER_ALTERNATE << TX_MODER_SHIFT);
}

}  // namespace

// The same frame as JacdacUartPort::send(), with the bytes written by the CPU instead of the
// DMA and the interrupts always on. The emulator takes commands on Serial (LPUART1, no FIFO at
// 115200 baud): a character that arrives while the interrupts are off is overrun. The line is
// timed by the USART and the delays, not by the interrupts, so a frame survives an interrupt in
// the middle.
void EmulatorPort::send(const uint8_t* frame, size_t n) {
    GPIOB->OTYPER &= ~TX_BIT;  // push-pull while sending
    lowFor(JACDAC_BREAK_US);
    delayMicroseconds(JACDAC_GAP_US);
    for (size_t i = 0; i < n; ++i) {
        while ((USART1->ISR & USART_ISR_TXE) == 0) {
        }
        USART1->TDR = frame[i];
    }
    while ((USART1->ISR & USART_ISR_TC) == 0) {
    }
    lowFor(JACDAC_FINAL_BREAK_US);  // end of frame for the STM32 receivers of the modules
    GPIOB->OTYPER |= TX_BIT;
}

// The busy flag of the USART alone, without the window of silence of the library port
// (JACDAC_QUIET_US): the main loop of the emulator asks at each turn and must not wait there.
bool EmulatorPort::receiving() {
    return (USART1->ISR & USART_ISR_BUSY) != 0;
}

bool EmulatorPort::quiet(uint32_t us) {
    const uint32_t start = micros();
    do {
        if ((GPIOB->IDR & RX_BIT) == 0) {
            return false;
        }
    } while (micros() - start < us);
    return true;
}
