// SPDX-License-Identifier: GPL-3.0-or-later

// What the drivers need from the chip and Arduino does not give: the unique ID, a cycle counter,
// some entropy and an interrupt mask. Internal to the library: STeaMi.h does not list this header.
//
// One target is defined, never chosen by the build system since the Arduino IDE compiles every
// file: STEAMI_TARGET_STM32 (the board), STEAMI_TARGET_HOST (the native tests) or
// STEAMI_TARGET_SIM (a simulator, which defines STEAMI_SIM).
//
// SteamiPlatformStm32.cpp implements the board. Elsewhere SteamiPlatformDefault.cpp has weak
// functions that answer zero: a test or a simulator defines its own.

#pragma once

#include <stddef.h>
#include <stdint.h>

#if defined(STEAMI_SIM)
#define STEAMI_TARGET_SIM 1
#elif defined(ARDUINO_ARCH_STM32)
#define STEAMI_TARGET_STM32 1
#elif defined(UNIT_TEST)
#define STEAMI_TARGET_HOST 1
#else
#error "STeaMi: unknown target. Select a STeaMi board, or define STEAMI_SIM for a simulator."
#endif

#ifdef STEAMI_TARGET_STM32
#include <Arduino.h>
#endif

constexpr size_t STEAMI_UNIQUE_ID_SIZE = 12;

/// Writes the unique ID of the chip.
void steamiUniqueId(uint8_t id[STEAMI_UNIQUE_ID_SIZE]);

/// A number that changes from one call to the next. Not a random generator: mix it into a seed.
uint32_t steamiEntropy();

#ifdef STEAMI_TARGET_STM32

// Inline: the interrupt of the microphone uses them.

/// Processor cycles, modulo 2^32. The STM32 core starts the counter at boot.
inline uint32_t steamiCycleCounter() {
#ifdef DWT_BASE
    return DWT->CYCCNT;
#else
    return 0;
#endif
}

/// Starts the cycle counter if it is stopped.
inline void steamiEnableCycleCounter() {
#ifdef DWT_BASE
    if ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) == 0) {
        CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
        DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    }
#endif
}

/// Masks the interrupts for the lifetime of the object, then restores the previous state.
class SteamiInterruptGuard {
   public:
    SteamiInterruptGuard() : _primask(__get_PRIMASK()) { __disable_irq(); }
    ~SteamiInterruptGuard() {
        if (_primask == 0) {
            __enable_irq();
        }
    }
    SteamiInterruptGuard(const SteamiInterruptGuard&) = delete;
    SteamiInterruptGuard& operator=(const SteamiInterruptGuard&) = delete;

   private:
    uint32_t _primask;
};

#else

uint32_t steamiCycleCounter();
void steamiEnableCycleCounter();

class SteamiInterruptGuard {
   public:
    SteamiInterruptGuard() {}  // user-provided: no unused-variable warning
    SteamiInterruptGuard(const SteamiInterruptGuard&) = delete;
    SteamiInterruptGuard& operator=(const SteamiInterruptGuard&) = delete;
};

#endif
