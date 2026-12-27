// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <Wire.h>

#include "SteamiDaplinkBridgeCore.h"

// Arduino class of the DAPLink bridge: see SteamiDaplinkBridgeCore.h for the methods.
class SteamiDaplinkBridge : public SteamiDaplinkBridgeCore {
   public:
    SteamiDaplinkBridge(TwoWire& wire = Wire, uint8_t address = DAPLINK_BRIDGE_DEFAULT_ADDR)
        : SteamiDaplinkBridgeCore(wire, address) {}
};
