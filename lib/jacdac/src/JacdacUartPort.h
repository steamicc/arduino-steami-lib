// SPDX-License-Identifier: GPL-3.0-or-later
// The Jacdac connector of the STeaMi board: USART1 at 1 Mbaud in single-wire mode (PB6 open
// drain at rest; PB7, tied to it on the board, is only read as a pin), reception by DMA1 channel 2
// into a circular ring, transmission by DMA1 channel 3.
//
// The DMA half and complete interrupts call Jacdac.pollFromIsr(), so the modules keep their
// state while the sketch waits in delay(). This file defines DMA1_Channel2_IRQHandler(); define
// STEAMI_JACDAC_NO_DMA_IRQ_HANDLER (build_opt.h of the sketch, or build_flags) when another
// library needs that interrupt, and call JacdacUartPort::handleDmaInterrupt() from yours.
//
// The interrupt of channel 3 ends each frame: at the top priority, it arms the break that the
// USART sends right after the last byte, so an interrupt of a lower priority cannot leave a
// silence there (real modules restart on a silence of 60 us inside a frame). This file defines
// DMA1_Channel3_IRQHandler() too. STEAMI_JACDAC_NO_DMA_IRQ_HANDLER leaves it out and leaves
// that interrupt off: send() then arms the break itself, later when another interrupt runs at
// that moment. A sketch that wants it back defines DMA1_Channel3_IRQHandler(), calls
// JacdacUartPort::handleSendInterrupt() from it and enables DMA1_Channel3_IRQn.
//
// The interrupt of channel 2 also runs the background tick of the bus (Jacdac.tickFromIsr()): it
// reads the line, sends the client announce of the board every 500 ms and, one frame at a time,
// what a restarted module is written again. The system tick raises it when one of them is due. This
// file defines HAL_SYSTICK_Callback() for that; define STEAMI_JACDAC_NO_SYSTICK_CALLBACK when the
// sketch needs its own, and call JacdacUartPort::handleTick() from it.
//
// Each frame of the line also goes to a web page connected by USB, if there is one: the Jacdac
// tab of the STeaMi Python editor, the dashboard of the wiki (see JacdacBridge.h). The page
// raises the interrupt of the segment LCD, which the board does not have: this file defines
// LCD_IRQHandler(). Define STEAMI_JACDAC_NO_USB_BRIDGE to leave all this out.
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
    void heard(const uint8_t* frame, size_t n) override;
    bool stretched() override { return _stretched; }

    /// Body of DMA1_Channel2_IRQHandler().
    static void handleDmaInterrupt();
    /// Body of DMA1_Channel3_IRQHandler().
    static void handleSendInterrupt();
    /// Body of HAL_SYSTICK_Callback().
    static void handleTick();
    /// Body of LCD_IRQHandler(): the page has taken a frame.
    static void handleBridgeInterrupt();

   private:
    uint16_t _tail = 0;  // next byte of the ring to read
    // The start gap of the last frame was stretched. Written by send(), from the sketch or from
    // the interrupt that sends the announce of the board.
    volatile bool _stretched = false;
};
