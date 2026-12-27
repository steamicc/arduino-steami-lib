// SPDX-License-Identifier: GPL-3.0-or-later

// Events of the drivers on CODAL. The source of a measure is the CODAL identifier of its quantity
// (DEVICE_ID_THERMOMETER...), not of its chip: a program does not depend on the board revision.

#pragma once

#include <stdint.h>

/// Value of the event "a new measure is ready".
constexpr uint16_t STEAMI_EVT_DATA_UPDATE = 1;

/// Source of the internal ticks that start the measures. Their value is the address of the chip.
constexpr uint16_t STEAMI_ID_SAMPLER = 50;

/// Sources of the measures that have no identifier in CODAL. DEVICE_ID_GESTURE is the one of the
/// gestures of an accelerometer.
constexpr uint16_t STEAMI_ID_HAND_GESTURE = 51;
constexpr uint16_t STEAMI_ID_PROXIMITY = 52;

/// Source of the events of MENU. The other buttons have their identifier in CODAL
/// (DEVICE_ID_BUTTON_A...).
constexpr uint16_t STEAMI_ID_BUTTON_MENU = 53;
