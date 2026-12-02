// SPDX-License-Identifier: GPL-3.0-or-later
//
// CombinationLock — a digital combination lock on the D-PAD.
//
// Enter the secret sequence UP UP DOWN LEFT RIGHT to unlock. Each button
// counts once it is released, and the serial monitor shows the input so far.
// A wrong button prints WRONG and the attempt starts again; the full
// sequence prints UNLOCKED and the lock waits for a new attempt.
//
// The four D-PAD buttons are inputs of the MCP23009E I/O expander, on the
// STeaMi internal I2C bus; the driver uses the board's bus, Steami.wire().
//
// Wiring: no external hookup needed. Open the serial monitor at 115200 baud.
// Port of the MicroPython example lib/mcp23009e/examples/combination_lock.py.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiMCP23009E.h>

// No interrupt pin: INT_EXPANDER (PB0) shares EXTI line 0 with MENU_BUTTON (PA0).
SteamiMCP23009E expander(Steami.wire(), RST_EXPANDER, MCP23009_I2C_ADDR);

struct DpadButton {
    uint8_t pin;
    const char* name;
};

static const DpadButton kButtons[] = {
    {MCP23009_BTN_UP, "UP"},
    {MCP23009_BTN_DOWN, "DOWN"},
    {MCP23009_BTN_LEFT, "LEFT"},
    {MCP23009_BTN_RIGHT, "RIGHT"},
};

static const char* const kSecret[] = {"UP", "UP", "DOWN", "LEFT", "RIGHT"};
static const size_t kSecretLength = sizeof(kSecret) / sizeof(kSecret[0]);

// The buttons entered so far; an attempt never grows past the secret.
const char* entered[kSecretLength];
size_t enteredCount = 0;

void wait_all_released() {
    while (true) {
        bool released = true;
        for (const auto& button : kButtons) {
            if (expander.getLevel(button.pin) != MCP23009_LOGIC_HIGH) {
                released = false;
                break;
            }
        }
        if (released) {
            return;
        }
        delay(20);
    }
}

// Wait for a button to be pressed and released, and return its name.
const char* wait_for_button() {
    wait_all_released();
    while (true) {
        for (const auto& button : kButtons) {
            if (expander.getLevel(button.pin) == MCP23009_LOGIC_LOW) {
                while (expander.getLevel(button.pin) == MCP23009_LOGIC_LOW) {
                    delay(20);
                }
                return button.name;
            }
        }
        delay(20);
    }
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
    }

    expander.begin();

    for (const auto& button : kButtons) {
        expander.setup(button.pin, MCP23009_DIR_INPUT, MCP23009_PULLUP);
    }

    Serial.println("=================================");
    Serial.println("Combination Lock");
    Serial.println("=================================");
    Serial.println();
    Serial.println("Enter the secret D-PAD sequence.");
    Serial.println();
}

void loop() {
    const char* button = wait_for_button();
    entered[enteredCount++] = button;

    Serial.print("Input: ");
    for (size_t i = 0; i < enteredCount; i++) {
        if (i > 0) {
            Serial.print("-");
        }
        Serial.print(entered[i]);
    }
    Serial.println();

    // The names come from kButtons and kSecret: compare the text, not the pointers.
    if (strcmp(button, kSecret[enteredCount - 1]) != 0) {
        Serial.println("WRONG");
        enteredCount = 0;
        Serial.println();
        return;
    }

    if (enteredCount == kSecretLength) {
        Serial.println("UNLOCKED");
        enteredCount = 0;
        Serial.println();
    }
}
