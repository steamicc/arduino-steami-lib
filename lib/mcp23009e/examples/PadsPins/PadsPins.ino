// SPDX-License-Identifier: GPL-3.0-or-later
//
// PadsPins — light the LED on pad P28 while pad P24 is tied to ground, with
// the MCP23009Pin class on the board's shared expander.
//
// Wiring: an LED in series with a 220 ohm resistor between 3V3 (anode) and
// P28 (cathode), and a crocodile clip wire between P24 and a GND pad.
// P24 has the pull-up on: it reads 1 when open and 0 when tied to ground.
// The expander output is open-drain, so P28 at 0 sinks the current and the
// LED lights; P28 at 1 turns it off.
//
// The MCP23009E sits on the STeaMi internal I2C bus; Steami.mcp23009e() gives
// the expander the board builds on its own bus, Steami.wire(). Open the
// serial monitor at 115200 baud.
// Port of the MicroPython block "Les pads avec le driver mcp23009e" of the
// STeaMi wiki.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiMCP23009E.h>

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for a connected monitor — on the STeaMi USB CDC
        // !Serial stays true until the host enumerates.
    }

    // nullptr when the expander does not answer.
    SteamiMCP23009E* expander = Steami.mcp23009e();
    if (expander == nullptr) {
        Serial.println("MCP23009E not detected — no expander to drive.");
        while (true) {
            delay(1000);
        }
    }

    // P24 as an input with its pull-up, P28 as an output set to 1 (LED off).
    MCP23009Pin contact(*expander, STEAMI_PAD_P24, MCP23009Pin::IN, MCP23009Pin::PULL_UP);
    MCP23009Pin led(*expander, STEAMI_PAD_P28, MCP23009Pin::OUT, 0xFF, 1);

    Serial.println("P24 to GND: the LED on P28 lights.");

    // Copy P24 to P28 every 20 ms; the pins stay local to this endless loop.
    while (true) {
        led.value(contact.value());  // P24 grounded: P28 at 0, LED on
        delay(20);
    }
}

void loop() {}
