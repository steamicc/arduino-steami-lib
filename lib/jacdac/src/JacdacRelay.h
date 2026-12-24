// SPDX-License-Identifier: GPL-3.0-or-later
// Relay of the KittenBot Jacdac kit B. The state is read from the module: one that restarts
// opens its contact, and the library does not close it again by itself.
#pragma once

#include "JacdacModule.h"

class JacdacRelayService : public JacdacService {
   public:
    JacdacRelayService() : JacdacService(0x183FE656) {}
    bool setActive(bool active);
    /// False without an answer.
    bool isActive();
};

class JacdacRelay : public JacdacModule {
   public:
    explicit JacdacRelay(int number = 0)
        : JacdacModule("Relay", "JacdacRelay", _list, 1, nullptr, 0, number) {}

    /// Closes the contact.
    void on();
    /// Opens the contact.
    void off();
    /// True when the contact is closed, false without the module.
    bool isOn();

   protected:
    bool needsPower() const override { return true; }

   private:
    JacdacRelayService _relay;
    JacdacService* _list[1] = {&_relay};
};
