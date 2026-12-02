// SPDX-License-Identifier: GPL-3.0-or-later
//
// DpadPiano — play notes on the on-board buzzer with the D-PAD.
//
//   UP    -> C
//   RIGHT -> D
//   DOWN  -> E
//   LEFT  -> F
//
// A note plays as long as its button is held. With two or more buttons
// held, the note of the first one in the list above plays one octave
// higher. The serial monitor prints each new note. MENU stops the piano:
// the buzzer goes quiet and the sketch does nothing more until the next
// reset.
//
// The four D-PAD buttons are inputs of the MCP23009E I/O expander, on the
// STeaMi internal I2C bus; the driver uses the board's bus, Steami.wire().
// MENU_BUTTON and SPEAKER are pins of the STM32 exported by the STeaMi
// variant.
//
// Wiring: no external hookup needed. Open the serial monitor at 115200 baud.
// Port of the MicroPython example lib/mcp23009e/examples/dpad_piano.py.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiMCP23009E.h>

// No interrupt pin: INT_EXPANDER (PB0) shares EXTI line 0 with MENU_BUTTON (PA0).
SteamiMCP23009E expander(Steami.wire(), RST_EXPANDER, MCP23009_I2C_ADDR);

struct PianoKey {
    uint8_t pin;
    const char* name;
    unsigned int lowHz;   // C4, D4, E4, F4
    unsigned int highHz;  // C5, D5, E5, F5
};

static const PianoKey kKeys[] = {
    {MCP23009_BTN_UP, "UP", 262, 523},
    {MCP23009_BTN_RIGHT, "RIGHT", 294, 587},
    {MCP23009_BTN_DOWN, "DOWN", 330, 659},
    {MCP23009_BTN_LEFT, "LEFT", 349, 698},
};

const PianoKey* lastKey = nullptr;
bool lastHigh = false;
unsigned int lastFrequency = 0;
bool running = true;

void wait_menu_release() {
    while (digitalRead(MENU_BUTTON) == LOW) {
        delay(20);
    }
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
    }

    pinMode(MENU_BUTTON, INPUT_PULLUP);

    expander.begin();

    for (const auto& key : kKeys) {
        expander.setup(key.pin, MCP23009_DIR_INPUT, MCP23009_PULLUP);
    }

    Serial.println("=================================");
    Serial.println("D-PAD Piano");
    Serial.println("=================================");
    Serial.println();
    Serial.println("UP    -> C");
    Serial.println("RIGHT -> D");
    Serial.println("DOWN  -> E");
    Serial.println("LEFT  -> F");
    Serial.println("Two or more buttons -> higher octave");
    Serial.println("MENU  -> exit");
    Serial.println();
}

void loop() {
    if (!running) {
        return;
    }

    if (digitalRead(MENU_BUTTON) == LOW) {
        Serial.println("Menu button pressed, exiting piano.");
        wait_menu_release();
        noTone(SPEAKER);
        running = false;
        return;
    }

    // The first held key gives the note; a second held key raises the octave.
    const PianoKey* key = nullptr;
    uint8_t pressedCount = 0;
    for (const auto& candidate : kKeys) {
        if (expander.getLevel(candidate.pin) == MCP23009_LOGIC_LOW) {
            if (key == nullptr) {
                key = &candidate;
            }
            pressedCount++;
        }
    }

    if (key == nullptr) {
        if (lastFrequency != 0) {
            noTone(SPEAKER);
        }
        lastKey = nullptr;
        lastHigh = false;
        lastFrequency = 0;
        delay(20);
        return;
    }

    bool high = pressedCount >= 2;
    unsigned int frequency = high ? key->highHz : key->lowHz;

    if (key != lastKey || high != lastHigh) {
        Serial.print("Playing: ");
        Serial.print(key->name);
        Serial.print(" - ");
        Serial.print(frequency);
        Serial.print(" Hz (");
        Serial.print(high ? "high" : "low");
        Serial.println(" octave)");
        tone(SPEAKER, frequency);
        lastKey = key;
        lastHigh = high;
        lastFrequency = frequency;
    }

    delay(20);
}
