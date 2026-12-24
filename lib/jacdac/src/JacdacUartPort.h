// SPDX-License-Identifier: GPL-3.0-or-later
// The Jacdac connector of the STeaMi board: USART1 at 1 Mbaud on one wire (PB6 TX open drain,
// PB7 RX, tied together on the board), reception by DMA1 channel 2 into a circular ring,
// transmission by DMA1 channel 3.
//
// The DMA half and complete interrupts call Jacdac.pollFromIsr(), so the modules keep their
// state while the sketch waits in delay(). This file defines DMA1_Channel2_IRQHandler(); define
// STEAMI_JACDAC_NO_DMA_IRQ_HANDLER (build_opt.h of the sketch, or build_flags) when another
// library needs that interrupt, and call JacdacUartPort::handleDmaInterrupt() from yours.
//
// The same interrupt sends the client announce of the board every 500 ms: the system tick
// raises it when the announce is due. This file defines HAL_SYSTICK_Callback() for that; define
// STEAMI_JACDAC_NO_SYSTICK_CALLBACK when the sketch needs its own, and call
// JacdacUartPort::handleTick() from it.
#pragma once

#include "JacdacPort.h"

class JacdacUartPort : public JacdacPort {
   public:
    void begin() override;
    size_t read(uint8_t* out, size_t cap) override;
    void send(const uint8_t* frame, size_t n) override;
    void sendFromIsr(const uint8_t* frame, size_t n) override;
    void boardId(uint8_t id[JACDAC_ID_SIZE]) override;
    bool receiving() override;

    /// Body of DMA1_Channel2_IRQHandler().
    static void handleDmaInterrupt();
    /// Body of HAL_SYSTICK_Callback().
    static void handleTick();

   private:
    uint16_t _tail = 0;  // next byte of the ring to read
};
