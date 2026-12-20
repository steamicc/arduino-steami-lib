// SPDX-License-Identifier: GPL-3.0-or-later
// What a Jacdac module's receiver does with a measured frame (jd_physical.c and uart.c of
// jacdac-c and jacdac-stm32x0, followed literally): accept it, or drop it with a reason. No
// Arduino header: it builds in the native env.
#pragma once

#include <stdint.h>

#include "LineDecoder.h"

enum class Drop : uint8_t { None, Timeout, Short, Crc, Size, Uart };

struct ReceiverSettings {
    // Time from the end of the start pulse until the USART can catch a start bit.
    uint32_t rxReadyUs = 10;
    // Window after a framing error in which a falling edge makes the module panic.
    uint32_t panicWindowUs = 1;
};

struct Verdict {
    Drop drop;
    bool wouldPanic;
};

Verdict judgeFrame(const FrameShape& shape, const ReceiverSettings& s);
