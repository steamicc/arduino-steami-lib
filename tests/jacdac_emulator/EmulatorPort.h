// SPDX-License-Identifier: GPL-3.0-or-later
// The Jacdac line of the emulator board: the library port, with a send() that leaves the
// interrupts on and a receiving() that never waits.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "JacdacUartPort.h"

class EmulatorPort : public JacdacUartPort {
   public:
    void send(const uint8_t* frame, size_t n) override;
    bool receiving() override;
    // Watches the line for `us` microseconds: false as soon as it is low. Unlike receiving(), it
    // sees the start pulse of a frame and the silence before its first byte.
    bool quiet(uint32_t us);
};
