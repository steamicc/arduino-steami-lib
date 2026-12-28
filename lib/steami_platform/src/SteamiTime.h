// SPDX-License-Identifier: GPL-3.0-or-later

// The time, for the driver cores. Given by each platform (SteamiTimeArduino.cpp for Arduino).

#pragma once

#include <stdint.h>

/// Milliseconds since the start, modulo 2^32: compare two values with an unsigned subtraction.
uint32_t steamiMillis();

/// Waits at least `ms` milliseconds. Other tasks may run meanwhile on a platform that has some.
/// Never from an interrupt.
void steamiSleepMs(uint32_t ms);

/// Waits at least `us` microseconds, up to 1000, without letting the other tasks run.
void steamiWaitUs(uint32_t us);
