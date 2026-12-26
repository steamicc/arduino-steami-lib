// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <SPI.h>
#include <SteamiPlatform.h>
#include <Wire.h>
#include <stdint.h>

#include "SteamiTypes.h"

/// Disable the automatic idle eyes displayed before setup() on the board.
/// Calling this before setup() (typically via #define STEAMI_NO_BOOT_EYES before
/// #include <STeaMi.h>) prevents initVariant() from touching the I2C bus or display.
void steamiDisableBootEyes();

/// True when automatic boot eyes have been disabled.
bool steamiBootEyesDisabled();

/// Display the STeaMi idle eyes (yellow arcs on black for V1c GC9A01, white arcs on black
/// for V1a/V1b SSD1327) on the board screen. Returns true when a panel was driven.
/// Silent, leaves Steami detection and claim state untouched, and allocates no heap memory.
bool steamiShowIdleEyes();

/// Dependency-injected overload used on host tests and custom buses.
/// When forced is SteamiRelease::UNKNOWN, detects V1c vs V1a/V1b by I2C probe on wire.
bool steamiShowIdleEyes(TwoWire& wire, SPIClass& spi, uint8_t dc, uint8_t rst, uint8_t cs,
                        SteamiRelease forced = SteamiRelease::UNKNOWN);

/// Internal anchor used by SteamiBoot.h to link initVariant() into sketches that include
/// STeaMi.h without referencing Steami directly (for example SteamiLed-only sketches).
void steamiLinkBootEyes();

#ifdef STEAMI_NO_BOOT_EYES
#ifndef STEAMI_NO_BOOT_EYES_REGISTERED_
#define STEAMI_NO_BOOT_EYES_REGISTERED_
namespace {
struct SteamiNoBootEyesRegistrar {
    SteamiNoBootEyesRegistrar() { steamiDisableBootEyes(); }
};
const SteamiNoBootEyesRegistrar steamiNoBootEyesRegistrar_;
}  // namespace
#endif
#elif defined(STEAMI_TARGET_STM32) && !defined(UNIT_TEST) && !defined(STEAMI_BOOT_IMPL)
// UNIT_TEST: a board suite does not link the boot eyes by itself.
namespace {
struct SteamiBootEyesAnchor {
    SteamiBootEyesAnchor() { steamiLinkBootEyes(); }
};
const SteamiBootEyesAnchor steamiBootEyesAnchor_;
}  // namespace
#endif
