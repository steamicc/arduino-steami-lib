// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <SteamiDaplinkBridge.h>

#include "SteamiConfigCore.h"

// CODAL class of the settings of the board: the methods of SteamiConfigCore.h, the same as on
// Arduino, with std::string for the name. Call them from a fiber, after steami.init().
//
// save() erases the config zone, then writes it. The bridge keeps the other fibers out of each
// command, not out of the time between the two: call load() and save() from one fiber only.
class SteamiConfig : public SteamiConfigCore {
   public:
    explicit SteamiConfig(SteamiDaplinkBridge& bridge) : SteamiConfigCore(bridge) {}
};
