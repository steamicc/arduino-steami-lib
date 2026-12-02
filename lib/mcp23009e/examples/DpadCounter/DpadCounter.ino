// SPDX-License-Identifier: GPL-3.0-or-later
//
// DpadCounter — a counter driven by the D-PAD, printed on the serial monitor.
//
//   UP    -> increment
//   DOWN  -> decrement
//   LEFT  -> reset
//   RIGHT -> print the current value
//
// A press counts once it is released. The four D-PAD buttons are inputs of
// the MCP23009E I/O expander, on the STeaMi internal I2C bus; the driver uses
// the board's bus, Steami.wire().
//
// Wiring: no external hookup needed. Open the serial monitor at 115200 baud.
// Port of the MicroPython example lib/mcp23009e/examples/dpad_counter.py.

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

long value = 0;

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
    Serial.println("D-PAD Counter");
    Serial.println("=================================");
    Serial.println();
    Serial.println("UP=+1  DOWN=-1  LEFT=reset  RIGHT=print");
    Serial.println();
}

void loop() {
    const char* button = wait_for_button();

    if (strcmp(button, "UP") == 0) {
        value++;
        Serial.print("Increment -> ");
        Serial.println(value);
    } else if (strcmp(button, "DOWN") == 0) {
        value--;
        Serial.print("Decrement -> ");
        Serial.println(value);
    } else if (strcmp(button, "LEFT") == 0) {
        value = 0;
        Serial.print("Reset -> ");
        Serial.println(value);
    } else if (strcmp(button, "RIGHT") == 0) {
        Serial.print("Current value -> ");
        Serial.println(value);
    }
}
