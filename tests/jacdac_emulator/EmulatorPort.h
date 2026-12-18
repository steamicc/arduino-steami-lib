// SPDX-License-Identifier: GPL-3.0-or-later
// The Jacdac line of the emulator board: the library port, with a send() that leaves the
// interrupts on.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "JacdacUartPort.h"

class EmulatorPort : public JacdacUartPort {
   public:
    void send(const uint8_t* frame, size_t n) override;
};
