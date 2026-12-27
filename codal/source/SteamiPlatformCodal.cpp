// SPDX-License-Identifier: GPL-3.0-or-later

#include <SteamiPlatform.h>

// The tests on the computer give their own.
#ifdef STEAMI_ON_BOARD

#include <SteamiInterrupt.h>
#include <stm32_def.h>
#include <string.h>

void steamiUniqueId(uint8_t id[STEAMI_UNIQUE_ID_SIZE]) {
    memcpy(id, reinterpret_cast<const void*>(UID_BASE), STEAMI_UNIQUE_ID_SIZE);
}

#endif
