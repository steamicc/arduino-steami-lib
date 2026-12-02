// SPDX-License-Identifier: GPL-3.0-or-later
//
// MenuNavigation — a small menu on the board screen, driven by the D-PAD
// read through the MCP23009E driver.
//
//   UP / DOWN -> move in the menu (the selection wraps around)
//   RIGHT     -> open the selected item
//   LEFT      -> go back to the menu
//
// The menu lists three items, each with a fixed sample value: Battery
// 4.01 V, Press 1013 hPa and Hum 48.6 %. Opening an item shows its value
// and unit; no sensor is read. A press counts once it is released.
//
// The screen is SteamiScreen: the SSD1327 OLED on V1a/V1b, the round
// GC9A01 TFT on V1c, picked from the board release. screen.begin() comes
// first in setup(): the V1c frame buffer is 115 200 bytes in one block, and
// it is easiest to get while the heap is still empty.
//
// The four D-PAD buttons are inputs of the MCP23009E I/O expander, on the
// STeaMi internal I2C bus; the driver uses the board's bus, Steami.wire().
// lib/steami_board/examples/ScreenMenu draws a similar menu with
// SteamiButtons instead of the driver.
//
// Wiring: no external hookup needed.
// Port of the MicroPython example lib/mcp23009e/examples/menu_navigation.py.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiMCP23009E.h>
#include <SteamiScreen.h>

SteamiScreen screen;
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

// The values are text, so the screen shows them as written ("4.01", not "4.0").
const char* const LABELS[] = {"Battery", "Press", "Hum"};
const char* const VALUES[] = {"4.01", "1013", "48.6"};
const char* const UNITS[] = {"V", "hPa", "%"};
const int ITEM_COUNT = sizeof(LABELS) / sizeof(LABELS[0]);

int selectedIndex = 0;
bool inDetail = false;

bool is_any_pressed() {
    for (const auto& button : kButtons) {
        if (expander.getLevel(button.pin) == MCP23009_LOGIC_LOW) {
            return true;
        }
    }
    return false;
}

void wait_all_released() {
    while (is_any_pressed()) {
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

void draw_menu(int index) {
    screen.clear();
    screen.title("MENU");
    screen.menu(LABELS, index);
    screen.subtitle("R:OK", "L:Back");
    screen.show();
}

void draw_detail(int index) {
    screen.clear();
    screen.title(LABELS[index]);
    screen.value(VALUES[index], UNITS[index]);
    screen.subtitle("L:Back");
    screen.show();
}

void setup() {
    Serial.begin(115200);  // the screen reports its errors here
    screen.begin();

    expander.begin();

    for (const auto& button : kButtons) {
        expander.setup(button.pin, MCP23009_DIR_INPUT, MCP23009_PULLUP);
    }

    draw_menu(selectedIndex);
}

void loop() {
    const char* button = wait_for_button();

    if (!inDetail) {
        if (strcmp(button, "UP") == 0) {
            selectedIndex = (selectedIndex - 1 + ITEM_COUNT) % ITEM_COUNT;
            draw_menu(selectedIndex);
        } else if (strcmp(button, "DOWN") == 0) {
            selectedIndex = (selectedIndex + 1) % ITEM_COUNT;
            draw_menu(selectedIndex);
        } else if (strcmp(button, "RIGHT") == 0) {
            draw_detail(selectedIndex);
            inDetail = true;
        }
    } else if (strcmp(button, "LEFT") == 0) {
        draw_menu(selectedIndex);
        inDetail = false;
    }
}
