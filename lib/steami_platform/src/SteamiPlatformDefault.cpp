// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiPlatform.h"

#ifndef STEAMI_TARGET_STM32

#include <string.h>

__attribute__((weak)) void steamiUniqueId(uint8_t id[STEAMI_UNIQUE_ID_SIZE]) {
    memset(id, 0, STEAMI_UNIQUE_ID_SIZE);
}

__attribute__((weak)) uint32_t steamiEntropy() {
    return 0;
}

__attribute__((weak)) uint32_t steamiCycleCounter() {
    return 0;
}

__attribute__((weak)) void steamiEnableCycleCounter() {}

#endif
