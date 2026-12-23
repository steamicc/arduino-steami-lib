// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - advertise a counter over BLE and print the STeaMi boards heard
// nearby (115200 baud).
//
// Works on every release (V1a, V1b and V1c) with the BLE HCI Layer wireless
// stack installed. Run it on two boards or more: each one advertises its name
// (STeaMi- and the end of its address) and a counter that goes up every
// second, and prints the boards it hears, strongest signal first, with their
// counter and signal strength.
//
// The frame is the one of the BLE scenarios (name, then an int16 in the
// manufacturer data): the MicroPython program lib/steami/examples/radio.py of
// micropython-steami-lib and the scenarios hear it too. Advertising and
// listening alternate inside SteamiRadio (0.2 to 0.7 s per cycle), so a counter
// can arrive a second late. loop() calls radio.update() at each turn and waits
// with millis(), not delay(): the radio switches and hears in update().

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiRadio.h>

const uint32_t PERIOD_MS = 1000;

SteamiRadio radio;
String boards[SteamiRadio::MAX_DEVICES];
int counter = 0;
uint32_t last = 0;
bool running = false;

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Serial is ready as soon as Serial.begin() returns on the STeaMi.
    }

    if (!radio.begin()) {
        Serial.print("No radio: ");
        Serial.println(radio.error());
        return;
    }
    Serial.print("This board: ");
    Serial.println(radio.name());
    radio.listen();
    running = true;
    last = millis() - PERIOD_MS;
}

void loop() {
    if (!running) {
        return;
    }
    radio.update();
    if (millis() - last < PERIOD_MS) {
        return;
    }
    last += PERIOD_MS;

    radio.advertise(counter);
    const int n = radio.devices(boards, SteamiRadio::MAX_DEVICES, "STeaMi");
    Serial.print("Sent ");
    Serial.print(counter);
    Serial.print(" - heard ");
    Serial.print(n);
    Serial.println(" board(s)");
    for (int i = 0; i < n; i++) {
        Serial.print("   ");
        Serial.print(boards[i]);
        Serial.print(" ");
        if (radio.hasValue(boards[i])) {
            Serial.print(radio.value(boards[i]));
        } else if (radio.hasText(boards[i])) {
            Serial.print(radio.text(boards[i]));
        } else {
            Serial.print("None");
        }
        Serial.print(" ");
        if (radio.heard(boards[i])) {
            Serial.print(radio.rssi(boards[i]));
        } else {
            Serial.print("None");
        }
        Serial.println(" dBm");
    }
    counter = (counter + 1) % 32768;
}
