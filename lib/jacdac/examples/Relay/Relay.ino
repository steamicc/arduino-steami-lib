// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Relay: closes the contact for one second out of two, ten times.
//
// Plug the module and the Power module of the KittenBot Jacdac kit B into the Jacdac connector of
// the STeaMi board, with a charger on the Power module: a relay needs more current than the board
// gives. 5 V and 1 A at most on the contact: never the mains.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

JacdacRelay relay;

void setup() {
    Serial.begin(115200);  // a missing module is reported there (J01)
    for (int i = 0; i < 10; i++) {
        relay.on();
        Serial.println(relay.isOn() ? "Relay on" : "Relay off");
        delay(1000);
        relay.off();
        Serial.println(relay.isOn() ? "Relay on" : "Relay off");
        delay(1000);
    }
}

void loop() {}
