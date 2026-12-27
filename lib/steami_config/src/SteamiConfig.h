// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <SteamiDaplinkBridge.h>

#include "SteamiConfigCore.h"

// Arduino class of the settings of the board: see SteamiConfigCore.h for the methods.
class SteamiConfig : public SteamiConfigCore {
   public:
    explicit SteamiConfig(SteamiDaplinkBridge& bridge) : SteamiConfigCore(bridge) {}

    using SteamiConfigCore::boardName;
    using SteamiConfigCore::setBoardName;

    void setBoardName(const String& name) { SteamiConfigCore::setBoardName(name.c_str()); }
    bool boardName(String& name) const {
        std::string stored;
        if (!SteamiConfigCore::boardName(stored)) {
            return false;
        }
        name = stored.c_str();
        return true;
    }
};
