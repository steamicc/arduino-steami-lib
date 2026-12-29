// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

// I2C address
constexpr uint8_t VL53L1X_I2C_DEFAULT_ADDR = 0x29;

// Device identification
constexpr uint16_t REG_MODEL_ID = 0x010F;
constexpr uint16_t VL53L1X_DEVICE_ID = 0xEACC;

// System control
constexpr uint16_t REG_SOFT_RESET = 0x0000;
constexpr uint8_t SOFT_RESET_ASSERT = 0x00;
constexpr uint8_t SOFT_RESET_RELEASE = 0x01;

// Default configuration start register
constexpr uint16_t REG_DEFAULT_CONFIG_START = 0x2D;

// Timing
constexpr uint16_t REG_RESULT_OSC_CALIBRATE_VAL = 0x0022;
constexpr uint16_t REG_RANGE_CONFIG_VCSEL_PERIOD_A = 0x001E;

// Settings of setFast()
constexpr uint16_t REG_VHV_TIMEOUT_LOOP_BOUND = 0x0008;
constexpr uint16_t REG_VHV_START = 0x000B;  // no name in ST's driver
constexpr uint16_t REG_PHASECAL_TIMEOUT = 0x004B;
// Timeout A (2 bytes), VCSEL period A, timeout B (2 bytes), VCSEL period B
constexpr uint16_t REG_RANGE_TIMEOUT_A = 0x005E;
constexpr uint16_t REG_VALID_PHASE_HIGH = 0x0069;
constexpr uint16_t REG_INTERMEASUREMENT_PERIOD = 0x006C;  // 4 bytes
constexpr uint16_t REG_SD_CONFIG_WOI = 0x0078;  // 2 bytes, then the initial phase, 2 bytes
constexpr uint16_t REG_OSC_CALIBRATE_VAL = 0x00DE;
constexpr uint16_t OSC_CALIBRATE_MASK = 0x03FF;

// Ranging control
constexpr uint16_t DEFAULT_BUDGET_MS = 100;  // time of a measure of the default configuration

constexpr uint16_t REG_SYSTEM_START = 0x0087;
constexpr uint8_t RANGING_START = 0x40;
constexpr uint8_t RANGING_STOP = 0x00;

// Interrupt
constexpr uint16_t REG_GPIO_HV_MUX_CTRL = 0x0030;
constexpr uint8_t GPIO_HV_MUX_CTRL_POLARITY = 0x10;
constexpr uint16_t REG_GPIO_TIO_HV_STATUS = 0x0031;
constexpr uint8_t GPIO_TIO_HV_STATUS_DATA_READY = 0x01;
constexpr uint16_t REG_SYSTEM_INTERRUPT_CLEAR = 0x0086;
constexpr uint8_t INTERRUPT_CLEAR = 0x01;

// Result registers
constexpr uint16_t REG_RESULT_RANGE_STATUS = 0x0089;
constexpr uint8_t RESULT_BLOCK_SIZE = 17;
constexpr uint8_t RESULT_DISTANCE_MSB_OFFSET = 13;
constexpr uint8_t RESULT_DISTANCE_LSB_OFFSET = 14;

// Range status: bits 4:0 of RESULT__RANGE_STATUS (byte 0 of the result block),
// mapped to the status codes of ST's VL53L1X ULD driver (VL53L1X_GetRangeStatus):
// 0 = valid, 1 = sigma failed, 2 = signal failed, 7 = wrap-around,
// 255 = unknown. Only the raw value 9 is a valid measure.
constexpr uint8_t RANGE_STATUS_MASK = 0x1F;
constexpr uint8_t RANGE_STATUS_RAW_VALID = 9;
constexpr uint8_t RANGE_STATUS_VALID = 0;
constexpr uint8_t RANGE_STATUS_UNKNOWN = 255;
constexpr uint8_t RANGE_STATUS_FROM_RAW[] = {255, 255, 255, 5,   2,   4,   1,   7,
                                             3,   0,   255, 255, 9,   13,  255, 255,
                                             255, 255, 10,  6,   255, 255, 11,  12};
