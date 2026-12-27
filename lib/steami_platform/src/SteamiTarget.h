// SPDX-License-Identifier: GPL-3.0-or-later

// Names the target, and includes nothing: a driver core can use it without Arduino.h.
//
// One name is defined, never chosen by the build system since the Arduino IDE compiles every
// file: STEAMI_TARGET_STM32 (the board, under Arduino), STEAMI_TARGET_CODAL (the board, under
// CODAL, which defines STEAMI_CODAL), STEAMI_TARGET_HOST (the native tests) or STEAMI_TARGET_SIM
// (a simulator, which defines STEAMI_SIM).

#pragma once

#if defined(STEAMI_SIM)
#define STEAMI_TARGET_SIM 1
#elif defined(STEAMI_CODAL)
#define STEAMI_TARGET_CODAL 1
#elif defined(ARDUINO_ARCH_STM32)
#define STEAMI_TARGET_STM32 1
#elif defined(UNIT_TEST)
#define STEAMI_TARGET_HOST 1
#else
#error "STeaMi: unknown target. Select a STeaMi board, or define STEAMI_SIM for a simulator."
#endif

// Defined as well when the code runs on the board, under Arduino or CODAL. The tests of codal/ on
// the computer are the CODAL target without it.
#if (defined(STEAMI_TARGET_STM32) || defined(STEAMI_TARGET_CODAL)) && defined(__arm__)
#define STEAMI_ON_BOARD 1
#endif
