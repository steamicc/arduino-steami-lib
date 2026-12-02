// SPDX-License-Identifier: GPL-3.0-or-later
//
// BinaryCounter — a 4-bit counter driven by the D-PAD and shown on four
// GPIO outputs of the MCP23009E expander.
//
//   UP    -> increment
//   DOWN  -> decrement
//   LEFT  -> reset
//   RIGHT -> print the current value
//
// The counter wraps around between 0 and 15. A press counts once it is
// released; the serial monitor then prints the value in decimal and binary.
// Bit 0 goes to GP0, bit 1 to GP1, bit 2 to GP2 and bit 3 to GP3, that is
// the crocodile pads P28, P29, P24 and P25 (the STEAMI_PAD_* numbers). A bit
// at 1 sets its output HIGH, a bit at 0 sets it LOW.
//
// The expander outputs are open-drain: they sink current to GND but cannot
// source it. An LED with a 220 ohm resistor from 3V3 to a pad (anode on 3V3)
// lights when the pad is LOW, so it shows the bit inverted: lit for 0, off
// for 1.
//
// The MCP23009E sits on the STeaMi internal I2C bus; the driver uses the
// board's bus, Steami.wire(). Open the serial monitor at 115200 baud.
// Port of the MicroPython example lib/mcp23009e/examples/binary_counter.py.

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

// Bit 0 first: GP0 (P28), GP1 (P29), GP2 (P24), GP3 (P25).
static const uint8_t kOutputPins[] = {MCP23009_GPIO1, MCP23009_GPIO2, MCP23009_GPIO3,
                                      MCP23009_GPIO4};

uint8_t counter = 0;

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

void update_outputs(uint8_t value) {
    for (uint8_t bitIndex = 0; bitIndex < 4; bitIndex++) {
        uint8_t bitValue = (value >> bitIndex) & 0x01;
        expander.setLevel(kOutputPins[bitIndex],
                          bitValue ? MCP23009_LOGIC_HIGH : MCP23009_LOGIC_LOW);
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

    for (uint8_t pin : kOutputPins) {
        expander.setup(pin, MCP23009_DIR_OUTPUT);
        expander.setLevel(pin, MCP23009_LOGIC_LOW);
    }

    counter = 0;
    update_outputs(counter);

    Serial.println("=================================");
    Serial.println("Binary Counter");
    Serial.println("=================================");
    Serial.println();
    Serial.println("Displaying the 4-bit value on GP0..GP3");
    Serial.println("UP=+1  DOWN=-1  LEFT=reset  RIGHT=print");
    Serial.println();
}

void loop() {
    const char* button = wait_for_button();

    if (strcmp(button, "UP") == 0) {
        counter = (counter + 1) & 0x0F;
    } else if (strcmp(button, "DOWN") == 0) {
        counter = (counter - 1) & 0x0F;
    } else if (strcmp(button, "LEFT") == 0) {
        counter = 0;
    }
    // RIGHT leaves the counter as it is and only prints it.

    update_outputs(counter);

    char binary[5];
    for (uint8_t bitIndex = 0; bitIndex < 4; bitIndex++) {
        binary[bitIndex] = ((counter >> (3 - bitIndex)) & 0x01) ? '1' : '0';
    }
    binary[4] = '\0';

    Serial.print("Value: ");
    Serial.print(counter);
    Serial.print("  Binary: ");
    Serial.println(binary);
}
