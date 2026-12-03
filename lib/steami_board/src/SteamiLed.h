// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

/// The RGB LED of the board: three MCU pins of the variant (LED_RED, LED_GREEN, LED_BLUE), one
/// per colour, each on or off (no brightness).
/// Works on every release (V1a, V1b and V1c) and needs no begin(): the first call sets the three
/// pins as outputs (off after a reset). Every SteamiLed object drives the same LED.
class SteamiLed {
   public:
    /// The colours of the LED: SteamiLed::RED, SteamiLed::GREEN and SteamiLed::BLUE.
    enum Color : uint8_t { RED, GREEN, BLUE };

    /// Touches no hardware.
    SteamiLed();

    /// Turns one colour on; the other two stay as they are (RED and BLUE together give magenta).
    void on(Color c);

    /// Turns the three colours off.
    void off();

    /// Turns one colour off.
    void off(Color c);

    /// Turns one colour on when it is off, off when it is on. Reads the level of the pin, so it
    /// follows the changes made by another SteamiLed object or by digitalWrite().
    void toggle(Color c);

   private:
    static constexpr uint8_t COUNT = 3;

    /// The pin of colour c (RED, GREEN or BLUE), after setting the three pins up on the first call.
    uint32_t pin(Color c);
    void write(Color c, bool lit);

    bool _ready = false;
};
