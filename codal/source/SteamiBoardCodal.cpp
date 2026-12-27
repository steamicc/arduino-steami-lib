// SPDX-License-Identifier: GPL-3.0-or-later

// What SteamiBoard needs from CODAL: everything comes from the object codal::STeaMi of the program.
// The library never makes a second object for a bus or a pin that this one already has.

#include <STeaMi.h>
#include <SteamiBoard.h>
#include <stdio.h>

using codal::default_device_instance;

void steamiSerialLog(const char* line) {
    if (steamiSerialLogOpen()) {
        printf("%s\r\n", line);
    }
}

bool steamiSerialLogOpen() {
    return default_device_instance != nullptr && default_device_instance->serial.getBaud() != 0;
}

SteamiBoardPins SteamiBoardPins::steami() {
    codal::STeaMiIO& io = default_device_instance->io;
    return {&io.intSda,  &io.intScl,  &io.resetExpander, &io.irqExpander,
            &io.buttonA, &io.buttonB, &io.buttonMenu};
}

// The bus starts by itself at the first transfer. Looked up on first use: the global objects of a
// program are built in no given order.
codal::STM32I2C& SteamiBoard::wire() {
    if (_wire == nullptr) {
        _wire = &default_device_instance->i2cInt;
    }
    return *_wire;
}

bool SteamiBoard::beginExpander() {
    // No interrupt pin: it shares its EXTI line with MENU, and CODAL keeps one callback per line.
    return _mcp23009e.emplace(wire(), *pins().expanderReset).begin();
}

SteamiGc9a01Backend::SteamiGc9a01Backend()
    : _tft(default_device_instance->spiInt, default_device_instance->io.misoDisplay,
           default_device_instance->io.resetDisplay, default_device_instance->io.csDisplay) {}

bool SteamiGc9a01Backend::begin() {
    return _tft.begin();
}

SteamiSsd1327Backend::SteamiSsd1327Backend()
    : _oled(default_device_instance->spiInt, default_device_instance->io.misoDisplay,
            default_device_instance->io.resetDisplay, default_device_instance->io.csDisplay) {}

bool SteamiSsd1327Backend::begin() {
    return _oled.begin();
}
