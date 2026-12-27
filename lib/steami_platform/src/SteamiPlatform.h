// SPDX-License-Identifier: GPL-3.0-or-later

// What the drivers need from the chip and Arduino does not give: the unique ID, a cycle counter,
// some entropy and an interrupt mask. Internal to the library: STeaMi.h does not list this header.
//
// SteamiTarget.h names the target.
//
// SteamiPlatformStm32.cpp implements the board. Elsewhere SteamiPlatformDefault.cpp has weak
// functions that answer zero: a test or a simulator defines its own.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "SteamiInterrupt.h"
#include "SteamiTarget.h"

#ifdef STEAMI_TARGET_STM32
#include <Arduino.h>
#endif

constexpr size_t STEAMI_UNIQUE_ID_SIZE = 12;

/// Writes the unique ID of the chip.
void steamiUniqueId(uint8_t id[STEAMI_UNIQUE_ID_SIZE]);

/// A number that changes from one call to the next. Not a random generator: mix it into a seed.
uint32_t steamiEntropy();
