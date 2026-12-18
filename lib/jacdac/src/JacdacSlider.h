// SPDX-License-Identifier: GPL-3.0-or-later
// Slider of the KittenBot Jacdac kit A.
#pragma once

#include "JacdacModule.h"

class JacdacPotentiometerService : public JacdacService {
   public:
    JacdacPotentiometerService() : JacdacService(0x1F274746) {}
    /// Position in percent (0 to 100; 8-bit resolution on the kit slider), NAN without an answer.
    float position();
};

class JacdacSlider : public JacdacModule {
   public:
    explicit JacdacSlider(int number = 0)
        : JacdacModule("Slider", "JacdacSlider", _list, 1, nullptr, 0, number) {}

    /// Position in percent (0 to 100), NAN without the module.
    float position();

    /// Prints `text`, waits until a free module of the kind is pressed, turned or moved, and
    /// binds to it. 0: no timeout. False when it timed out.
    bool choose(const char* text, uint32_t timeoutMs = 0) {
        return chooseByGesture(text, timeoutMs);
    }

   private:
    JacdacPotentiometerService _potentiometer;
    JacdacService* _list[1] = {&_potentiometer};
};
