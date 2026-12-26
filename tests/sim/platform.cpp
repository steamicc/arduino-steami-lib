// SPDX-License-Identifier: GPL-3.0-or-later

// What a simulator provides: the serial port and the functions of SteamiPlatform.h, which replace
// the weak ones of the library.

#include <Arduino.h>
#include <SteamiPlatform.h>
#include <stdio.h>
#include <string.h>

SimSerial Serial;

size_t SimSerial::write(uint8_t c) {
    return fputc(c, stdout) == EOF ? 0 : 1;
}

void steamiUniqueId(uint8_t id[STEAMI_UNIQUE_ID_SIZE]) {
    static const uint8_t SIM_ID[] = "STeaMi-SIM-0";
    static_assert(sizeof(SIM_ID) > STEAMI_UNIQUE_ID_SIZE, "12 characters");
    memcpy(id, SIM_ID, STEAMI_UNIQUE_ID_SIZE);
}

uint32_t steamiEntropy() {
    static uint32_t draws = 0;
    return ++draws;
}

uint32_t steamiCycleCounter() {
    return micros() * 64;  // 64 MHz
}
