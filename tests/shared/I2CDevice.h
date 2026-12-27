// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// Behavioural model of an I2C peripheral, for protocols the register map
// below cannot express (command frames, response buffers...). Attach one
// with attachDevice() of the fake bus, TwoWire or codal::STM32I2C; every transaction on its address
// then goes to the model instead of the register map.
class I2CDevice {
   public:
    virtual ~I2CDevice() = default;
    // One complete write transaction (everything between beginTransmission
    // and endTransmission). Return the Arduino endTransmission() status.
    virtual uint8_t onWrite(const std::vector<uint8_t>& frame) = 0;
    // One read transaction of `quantity` bytes.
    virtual std::vector<uint8_t> onRead(size_t quantity) = 0;
};
