// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiPlatform.h"

#ifdef STEAMI_TARGET_STM32

#include <string.h>

void steamiUniqueId(uint8_t id[STEAMI_UNIQUE_ID_SIZE]) {
    memcpy(id, reinterpret_cast<const void*>(UID_BASE), STEAMI_UNIQUE_ID_SIZE);
}

uint32_t steamiEntropy() {
    return micros();
}

#endif
