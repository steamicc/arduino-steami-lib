// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

/// The RGB LED of the board: three MCU pins (LED_RED, LED_GREEN and LED_BLUE of the variant), one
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

    /// Turns one colour on when it is off, off when it is on. It follows the changes made by
    /// another SteamiLed object. On Arduino it reads the level of the pin, so it follows
    /// digitalWrite() too.
    void toggle(Color c);

   private:
    static constexpr uint8_t COUNT = 3;

    void write(Color c, bool lit);

    // Given by each platform (SteamiLedArduino.cpp for Arduino), for a valid colour.
    static void beginPins();
    static void writePin(Color c, bool lit);
    static bool isLit(Color c);

    bool _ready = false;
};
