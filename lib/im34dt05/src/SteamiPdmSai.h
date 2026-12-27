// SPDX-License-Identifier: BSD-3-Clause
//
// SAI1 PDM capture of the STeaMi IMP34DT05 driver, adapted from
// STMicroelectronics' X-NUCLEO-IKS02A1-Audio library: see
// SteamiPdmSai.cpp for the origin, the changes and the licence.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "SteamiIMP34DT05_const.h"
#include "SteamiPdmSource.h"

// Called from the DMA interrupt.
typedef SteamiPdmBlockHandler SteamiPdmSaiHandler;

// Low-level acquisition behind the SteamiPdmSource of the board. MIC_CLK (PA3) is
// SAI1_CK1 and MIC_IN (PA10) is SAI1_D1, alternate function 3; SAI1
// block A runs in PDM mode and a circular DMA (DMA1 channel 1) fills a
// two-block buffer.
//
// Only built on the STM32WB55 (STeaMi); elsewhere every function fails.
class SteamiPdmSai {
   public:
    // True when this build can drive the hardware.
    static bool supported();

    // Configure clocks, pins, DMA and SAI1. Does not start the clock.
    static bool begin(SteamiPdmSaiHandler handler);

    // Start / stop the PDM clock and the DMA. The microphone powers
    // down when its clock stops.
    static bool start();
    static void stop();

    // Stop and release SAI1, the DMA channel and the pins.
    static void end();

    // Body of the DMA1 channel 1 interrupt. The library defines
    // DMA1_Channel1_IRQHandler() to call it, unless the build defines
    // STEAMI_IMP34DT05_NO_DMA_IRQ_HANDLER (for a sketch or library that
    // has its own handler: call this function from it to keep the
    // microphone working). Under CODAL, the vectors belong to codal-stm32,
    // which serves this channel by itself: nothing to call.
    static void handleDmaInterrupt();
};
