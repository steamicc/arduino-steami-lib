// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiDaplinkBridge.h"
#include "SteamiDaplinkFlashCore.h"

// The same class on every platform: see SteamiDaplinkFlashCore.h for the methods. Only the bridge
// that it is given knows the I2C bus.
class SteamiDaplinkFlash : public SteamiDaplinkFlashCore {
   public:
    using SteamiDaplinkFlashCore::SteamiDaplinkFlashCore;
};
