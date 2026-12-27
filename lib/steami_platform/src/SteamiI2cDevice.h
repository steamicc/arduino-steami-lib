// SPDX-License-Identifier: GPL-3.0-or-later

// One chip on an I2C bus: with SteamiTime.h, all that a driver core asks of its platform.
//
// A core inherits privately from this class instead of holding one as a member: its own fields then
// use the padding after the address, and the driver keeps its size.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "SteamiTarget.h"

#ifdef STEAMI_TARGET_CODAL
namespace codal {
class STM32I2C;
}
using SteamiI2cBus = codal::STM32I2C;
#else
class TwoWire;
using SteamiI2cBus = TwoWire;
#endif

class SteamiI2cDevice {
   public:
    /// `address` is on 7 bits on every platform. No bus traffic.
    SteamiI2cDevice(SteamiI2cBus& bus, uint8_t address) : _bus(&bus), _address(address) {}

    // Given by each platform (SteamiI2cDeviceArduino.cpp for Arduino).

    /// Sends one frame. Without `stop`, the bus is kept for the i2cReceive() that follows. A length
    /// of 0 only asks if the chip answers. True when the chip accepted everything.
    bool i2cSend(const uint8_t* data, size_t length, bool stop = true);

    /// Reads up to 256 bytes. Gives how many arrived, 0 on an error.
    size_t i2cReceive(uint8_t* data, size_t length);

    // The same everywhere (SteamiI2cDevice.cpp).

    /// Writes up to 8 bytes from a register, in one frame. False when the chip refused.
    bool i2cWrite(uint8_t reg, const uint8_t* data, size_t length);

    /// Reads bytes from a register, in one burst. All or nothing: on false, `data` holds zeros.
    /// The register goes out as given: a chip that wants an auto-increment bit gets it from its
    /// core.
    bool i2cRead(uint8_t reg, uint8_t* data, size_t length);

    /// Changes the bits of `mask` in a register and keeps the others. After a failed read, writes
    /// nothing: the chip keeps its settings. False on a bus error.
    bool i2cUpdate(uint8_t reg, uint8_t mask, uint8_t value);

   private:
    SteamiI2cBus* _bus;
    uint8_t _address;
};
