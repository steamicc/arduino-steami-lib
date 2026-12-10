// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - send messages between STeaMi boards over BLE and print the
// ones received (115200 baud).
//
// Works on every release (V1a, V1b and V1c) with the BLE HCI Layer wireless
// stack installed. Run it on two boards or more. Each board shows its radio
// name (STeaMi- and the end of its address) on the screen and on the serial
// monitor, then draws a small radio icon at the top of the screen while a
// message goes out or comes in. Press A to send ("ping", n) with n going up by
// one; every message received is printed with its sender, and the last one is
// shown at the bottom of the screen.
//
// It is the twin of lib/steami/examples/radio_messages.py of
// micropython-steami-lib: the boards of the two languages hear each other.
//
// A message of 22 bytes or less takes about 0.6 s to send, and the board hears
// nothing while it sends. Boards in different groups do not hear each other:
// change GROUP (0 to 255) on some of them to try.
//
// screen.begin() comes first in setup(): the V1c frame buffer is 115 200 bytes
// in one block, and it is easiest to get while the heap is still empty. The
// icon is drawn by the radio in a band at the top of the screen, outside the
// text drawn here.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiButtons.h>
#include <SteamiRadio.h>
#include <SteamiScreen.h>

const uint8_t GROUP = 0;

SteamiScreen screen;
SteamiButtons buttons;
SteamiRadio radio;
int count = 0;
bool running = false;
String lastLine;
String lastFrom;

// The name is centred with text(), not set with title() as the MicroPython twin does: the radio
// draws its icon in a band at the top of the screen and clears that band when the icon goes, which
// would erase a title.
void draw() {
    screen.clear();
    screen.text(radio.name().c_str());
    if (lastLine.length() > 0) {
        screen.subtitle(lastLine.c_str(), lastFrom.c_str());
    } else {
        screen.subtitle("A: send");
    }
    screen.show();
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Serial is ready as soon as Serial.begin() returns on the STeaMi.
    }

    screen.begin();
    buttons.begin();
    if (!radio.begin()) {
        Serial.print("No radio: ");
        Serial.println(radio.error());
        return;
    }

    radio.setGroup(GROUP);
    radio.showActivity(screen);
    radio.listen();

    Serial.print("This board: ");
    Serial.print(radio.name());
    Serial.print(" - group ");
    Serial.println(GROUP);
    draw();
    running = true;
}

void loop() {
    if (!running) {
        return;
    }
    radio.update();

    if (buttons.wasPressed(SteamiButton::A)) {
        count++;
        Serial.print("Sending ping ");
        Serial.println(count);
        radio.sendValue("ping", count);
    }

    SteamiRadioMessage message;
    bool changed = false;
    while (radio.receive(message)) {
        Serial.print("From ");
        Serial.print(message.sender);
        Serial.print(" : ");
        if (message.kind == 0) {
            lastLine = message.value;
        } else {
            lastLine = message.name + " " + message.value;
        }
        lastFrom = "from " + message.sender;
        Serial.println(lastLine);
        changed = true;
    }
    if (changed) {
        draw();
    }
    delay(10);
}
