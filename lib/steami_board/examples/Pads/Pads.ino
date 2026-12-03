// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - use the crocodile pads P24 and P28 of the MCP23009E expander
// (115200 baud).
//
// The four pads P24, P25, P28 and P29 are GPIO 0 to 3 of the expander, not
// pins of the MCU: SteamiPad drives them through the expander driver the board
// shares with SteamiButtons. Works on every release (V1a, V1b and V1c).
//
// The expander outputs are open-drain: they sink current to GND but cannot
// source it, so the LED goes from 3V3 to the pad and lights when the pad is
// written LOW (false).
//
// Wiring: an LED with a 220 ohm resistor from 3V3 to P28 (anode on 3V3, cathode
// on P28), and a crocodile wire that touches P24 to GND. The LED lights while P24
// is grounded, and the buzzer beeps once (100 ms) each time the contact is made.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiPad.h>

SteamiPad contact(STEAMI_PAD_P24);
SteamiPad light(STEAMI_PAD_P28);
int last = -1;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Serial is ready as soon as Serial.begin() returns on the STeaMi.
    }

    if (!contact.setInput(true)) {  // with the pull-up: an open pad reads 1
        Serial.print("No pad expander: ");
        Serial.println(contact.error());
        return;
    }
    light.write(true);  // released: LED off
}

void loop() {
    if (!contact.isAvailable()) {
        return;
    }
    const int level = contact.read();
    if (level < 0) {
        delay(20);
        return;  // bus error: try again
    }
    const int grounded = level == 0 ? 1 : 0;
    if (grounded != last) {
        light.write(grounded == 0);
        if (grounded) {
            tone(SPEAKER, 880, 100);
            Serial.println("P24 grounded: LED on");
        } else {
            Serial.println("P24 open: LED off");
        }
        last = grounded;
    }
    delay(20);
}
