// SPDX-License-Identifier: GPL-3.0-or-later

// What a driver that works in an interrupt needs: a mask and a cycle counter. A driver core can
// include it: no header of Arduino, of CODAL nor of the chip, only what every Cortex-M has.
//
// Inline on the board: the interrupt of the microphone uses them. Elsewhere,
// SteamiPlatformDefault.cpp has weak functions that answer zero: a test or a simulator defines its
// own.

#pragma once

#include <stdint.h>

#include "SteamiTarget.h"

#ifdef STEAMI_ON_BOARD

// The Cortex-M0 and M0+ have no cycle counter.
#if defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__) || defined(__ARM_ARCH_8M_MAIN__)
#define STEAMI_HAS_CYCLE_COUNTER 1
#endif

/// Processor cycles, modulo 2^32. The STM32 core of Arduino starts the counter at boot.
inline uint32_t steamiCycleCounter() {
#ifdef STEAMI_HAS_CYCLE_COUNTER
    return *reinterpret_cast<volatile uint32_t*>(0xE0001004);  // DWT->CYCCNT
#else
    return 0;
#endif
}

/// Starts the cycle counter if it is stopped.
inline void steamiEnableCycleCounter() {
#ifdef STEAMI_HAS_CYCLE_COUNTER
    volatile uint32_t& dwtCtrl = *reinterpret_cast<volatile uint32_t*>(0xE0001000);
    volatile uint32_t& demcr = *reinterpret_cast<volatile uint32_t*>(0xE000EDFC);
    constexpr uint32_t CYCCNTENA = 1UL << 0;
    constexpr uint32_t TRCENA = 1UL << 24;
    if ((dwtCtrl & CYCCNTENA) == 0) {
        demcr = demcr | TRCENA;
        dwtCtrl = dwtCtrl | CYCCNTENA;
    }
#endif
}

#ifdef STEAMI_TARGET_CODAL

// CODAL counts its masks, and unmasks when its count is zero: with a mask of our own, any call that
// masks for a moment (steamiMillis() for example) would unmask in the middle.
extern "C" void target_disable_irq();
extern "C" void target_enable_irq();

/// Masks the interrupts for the lifetime of the object, then restores the previous state.
class SteamiInterruptGuard {
   public:
    SteamiInterruptGuard() { target_disable_irq(); }
    ~SteamiInterruptGuard() { target_enable_irq(); }
    SteamiInterruptGuard(const SteamiInterruptGuard&) = delete;
    SteamiInterruptGuard& operator=(const SteamiInterruptGuard&) = delete;
};

#else

/// Masks the interrupts for the lifetime of the object, then restores the previous state.
class SteamiInterruptGuard {
   public:
    SteamiInterruptGuard() {
        __asm volatile("mrs %0, primask" : "=r"(_primask));
        __asm volatile("cpsid i" : : : "memory");
    }
    ~SteamiInterruptGuard() {
        if (_primask == 0) {
            __asm volatile("cpsie i" : : : "memory");
        }
    }
    SteamiInterruptGuard(const SteamiInterruptGuard&) = delete;
    SteamiInterruptGuard& operator=(const SteamiInterruptGuard&) = delete;

   private:
    uint32_t _primask;
};

#endif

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
