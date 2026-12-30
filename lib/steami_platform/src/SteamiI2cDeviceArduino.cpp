// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiI2cDevice.h"

#ifndef STEAMI_TARGET_CODAL

#include <Arduino.h>
#include <Wire.h>

#include "SteamiTime.h"

#if defined(STEAMI_TARGET_STM32) && defined(I2C_TIMINGR_PRESC) && !defined(USE_HALV2_DRIVER)
#include <stm32yyxx_ll_i2c.h>
#define STEAMI_I2C_CAN_RESTART
#endif

// After an error in the middle of a transfer, the core of STM32duino neither frees the lines nor
// starts the peripheral again: every later transfer then fails until the board restarts. Either a
// chip holds SDA in the middle of a byte, or the peripheral holds SCL for a byte nobody reads.
static bool isBlocked(TwoWire& bus) {
#if defined(STEAMI_I2C_CAN_RESTART)
    I2C_HandleTypeDef* handle = bus.getHandle();
    if (handle->State == HAL_I2C_STATE_RESET) {  // no begin() yet
        return false;
    }
    if (handle->State != HAL_I2C_STATE_READY) {
        return true;
    }
    // The STOP after a refused address may still be on its way: 100 us is ten bits at 100 kHz.
    for (uint8_t i = 0; i < 10; i++) {
        if (!LL_I2C_IsActiveFlag_BUSY(handle->Instance)) {
            return false;
        }
        steamiWaitUs(10);
    }
    return true;
#elif defined(STEAMI_TARGET_HOST)
    return bus.blocked();
#else
    (void)bus;
    return false;
#endif
}

// To call after a failed transfer. begin() sends clock pulses if SDA is low, then resets the
// peripheral and its driver, but goes back to 100 kHz.
static void freeIfBlocked(TwoWire& bus) {
    if (!isBlocked(bus)) {
        return;
    }
#if defined(STEAMI_I2C_CAN_RESTART)
    I2C_HandleTypeDef* handle = bus.getHandle();
    const uint32_t timing = handle->Init.Timing;
    bus.begin();
    LL_I2C_Disable(handle->Instance);
    LL_I2C_SetTiming(handle->Instance, timing);
    handle->Init.Timing = timing;
    LL_I2C_Enable(handle->Instance);
#elif defined(STEAMI_TARGET_HOST)
    const uint32_t clock = bus.clock();
    bus.begin();
    bus.setClock(clock);
#endif
}

bool SteamiI2cDevice::i2cSend(const uint8_t* data, size_t length, bool stop) {
    _bus->beginTransmission(_address);
    if (length > 0) {
        _bus->write(data, length);
    }
    if (_bus->endTransmission(stop) == 0) {
        return true;
    }
    freeIfBlocked(*_bus);
    return false;
}

size_t SteamiI2cDevice::i2cReceive(uint8_t* data, size_t length) {
#if defined(STM32_CORE_VERSION_MAJOR) && (STM32_CORE_VERSION_MAJOR < 3)
    if (length > 255) {  // the length is on 8 bits before the version 3 of the core
        return 0;
    }
    const size_t got = _bus->requestFrom(_address, static_cast<uint8_t>(length));
#else
    const size_t got = _bus->requestFrom(_address, length);
#endif
    if (got == 0 && length > 0) {
        freeIfBlocked(*_bus);
    }
    size_t n = 0;
    while (n < got && n < length && _bus->available()) {
        data[n++] = static_cast<uint8_t>(_bus->read());
    }
    return n;
}

#endif
