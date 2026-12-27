// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SteamiDaplinkBridgeCore.h"

// CODAL class of the DAPLink bridge: the methods of SteamiDaplinkBridgeCore.h, the same as on
// Arduino. Call them from fibers, after steami.init(). Several fibers may share one object, never
// two objects: the object makes the commands wait for each other.
class SteamiDaplinkBridge : public SteamiDaplinkBridgeCore {
   public:
    explicit SteamiDaplinkBridge(codal::STM32I2C& i2c,
                                 uint8_t address = DAPLINK_BRIDGE_DEFAULT_ADDR)
        : SteamiDaplinkBridgeCore(i2c, address) {}
};
