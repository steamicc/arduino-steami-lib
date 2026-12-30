// SPDX-License-Identifier: GPL-3.0-or-later

// What SteamiBoard needs from Arduino: its pins, its buses, the serial port and the boot eyes.

#include <Arduino.h>
#include <SteamiInternalSpi.h>

#include "SteamiBoard.h"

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

// begin() leaves the bus at 100 kHz, and it stays there. Without a battery, the BQ27441 starts
// again about twice a second and can cut a transfer. That is much rarer at 100 kHz than at 400 kHz,
// but it still happens: SteamiI2cDevice frees the bus then.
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
