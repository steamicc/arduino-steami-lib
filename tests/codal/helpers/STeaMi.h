// SPDX-License-Identifier: GPL-3.0-or-later

// The object of the target of the STeaMi, with the parts that the board layer takes from it.

#pragma once

#include "FakeCodal.h"

namespace codal {

struct STeaMiIO {
    STM32Pin intSda, intScl, resetExpander, irqExpander;
    STM32Pin buttonA, buttonB, buttonMenu;
    STM32Pin ledRed, ledGreen, ledBlue;
    STM32Pin misoDisplay, resetDisplay, csDisplay;
};

struct FakeSerial {
    uint32_t baudrate = 0;  // 0 before init()
    void init(uint32_t value) { baudrate = value; }
    uint32_t getBaud() const { return baudrate; }
};

class STeaMi;
inline STeaMi* default_device_instance = nullptr;

class STeaMi {
   public:
    STeaMi() : spiInt(io.misoDisplay, io.csDisplay) { default_device_instance = this; }
    ~STeaMi() { default_device_instance = nullptr; }
    STeaMi(const STeaMi&) = delete;
    STeaMi& operator=(const STeaMi&) = delete;

    STeaMiIO io;
    FakeSerial serial;
    STM32I2C i2cInt;
    STM32SPI spiInt;
};

}  // namespace codal
