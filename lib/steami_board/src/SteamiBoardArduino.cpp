// SPDX-License-Identifier: GPL-3.0-or-later

// What SteamiBoard needs from Arduino: its pins, its buses, the serial port and the boot eyes.

#include <Arduino.h>
#include <SteamiInternalSpi.h>
#include <SteamiTarget.h>

#include "SteamiBoard.h"

#if defined(STEAMI_TARGET_STM32) && defined(RCC_PERIPHCLK_I2C1) && !defined(USE_HALV2_DRIVER)
#include <stm32yyxx_ll_i2c.h>
#define STEAMI_KNOWN_I2C_TIMINGS
#endif

#define STEAMI_BOOT_IMPL
#include "SteamiBoot.h"

#ifdef ARDUINO
void steamiSerialLog(const char* line) {
    if (Serial) {
        Serial.println(line);
    }
}

bool steamiSerialLogOpen() {
    return static_cast<bool>(Serial);
}

extern "C" void initVariant() {
    if (!steamiBootEyesDisabled()) {
        (void)steamiShowIdleEyes();
    }
}
#endif

void steamiLinkBootEyes() {}

SteamiBoardPins SteamiBoardPins::steami() {
    return {static_cast<uint32_t>(I2C_INT_SDA),  static_cast<uint32_t>(I2C_INT_SCL),
            static_cast<uint32_t>(RST_EXPANDER), static_cast<uint32_t>(INT_EXPANDER),
            static_cast<uint32_t>(A_BUTTON),     static_cast<uint32_t>(B_BUTTON),
            static_cast<uint32_t>(MENU_BUTTON)};
}

// The fastest speed of the chips of the board: the APDS-9960 does not work at 1 MHz.
//
// setClock() searches the timings of a speed the first time: 0.3 s at 32 MHz, before setup() of
// every sketch, for the boot eyes use the bus. These are the values it finds for the clocks of the
// STM32 core: 32 MHz up to 3.1.0, then 64 MHz.
static void runAt400kHz(TwoWire& wire) {
#ifdef STEAMI_KNOWN_I2C_TIMINGS
    uint32_t timing = 0;
    switch (HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_I2C1)) {
        case 32000000:
            timing = 0x00B01626;
            break;
        case 64000000:
            timing = 0x10A11626;
            break;
        default:
            break;
    }
    if (timing != 0) {
        // As setClock() does, without the search.
        I2C_HandleTypeDef* handle = wire.getHandle();
        LL_I2C_Disable(handle->Instance);
        LL_I2C_SetTiming(handle->Instance, timing);
        handle->Init.Timing = timing;
        LL_I2C_Enable(handle->Instance);
        return;
    }
#endif
    wire.setClock(400000);
}

TwoWire& SteamiBoard::wire() {
    if (_wire == nullptr) {
#ifdef ARDUINO
        static TwoWire internal(I2C_INT_SDA, I2C_INT_SCL);
        _wire = &internal;
#else
        _wire = &Wire;
#endif
    }
    if (!_begun) {
        _wire->begin();
        runAt400kHz(*_wire);
        _begun = true;
    }
    return *_wire;
}

SPIClass& SteamiBoard::spi() {
    return steamiInternalSpi();
}

bool SteamiBoard::beginExpander() {
    // No interrupt pin: INT_EXPANDER (PB0) shares EXTI line 0 with MENU_BUTTON (PA0), which
    // SteamiButtons takes. poll() and interruptEvent() read the chip latch.
    return _mcp23009e.emplace(wire(), static_cast<uint8_t>(pins().expanderReset), MCP23009_I2C_ADDR)
        .begin();
}

void SteamiBoard::printInfo(Print& out) {
    printInfoTo(
        [](void* ctx, const char* line) {
            static_cast<Print*>(ctx)->println(line);
            return true;
        },
        &out, false);
}
