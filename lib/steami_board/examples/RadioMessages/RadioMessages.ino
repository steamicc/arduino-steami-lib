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
// one; every message received is printed with its sender, and the screen shows
// the last one: the sender, the value and its name, one below the other. A text
// too long for the screen ends with "...".
//
// It is the twin of lib/steami/examples/radio_messages.py of
// micropython-steami-lib: the boards of the two languages hear each other.
//
// A message of 22 bytes or less takes about 0.7 s to send with the icon (0.6 s
// without it), and the board hears nothing while it sends. Boards in different
// groups do not hear each other: change GROUP (0 to 255) on some of them to try.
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
const unsigned int LINE = 15;  // characters of a line of the screen

SteamiScreen screen;
SteamiButtons buttons;
SteamiRadio radio;
int count = 0;
bool running = false;
SteamiRadioMessage last;

// The text, or its start and "..." when it is too long for the screen. An
// accented letter takes two bytes but one place on the screen, so this counts
// the characters, not the bytes.
String fit(const String& text) {
    unsigned int characters = 0;
    unsigned int end = 0;  // where the start kept before "..." stops
    for (unsigned int i = 0; i < text.length(); i++) {
        if ((text[i] & 0xC0) == 0x80) {
            continue;  // the rest of an accented letter
        }
        if (characters == LINE - 3) {
            end = i;
        }
        characters++;
    }
    if (characters <= LINE) {
        return text;
    }
    return text.substring(0, end) + "...";
}

// Only the middle of the screen: clear() would wipe the radio icon at the top.
void drawMessage() {
    const int16_t h = screen.height();
    screen.rect(0, h / 4, screen.width(), h / 2, STEAMI_BLACK, true);
    // The value has its own line: cut, a number would look like another one.
    const String value = fit(last.value);
    const String name = fit(last.name);
    const String from = "From " + last.sender;
    screen.value(value.c_str(), name.c_str(), SteamiAt::CENTER, from.c_str(), STEAMI_WHITE, 1);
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
    // The title stands just below the band at the top of the screen where the radio draws its icon.
    screen.clear();
    screen.title(radio.name().c_str());
    screen.subtitle("A: send");
    screen.show();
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
        if (message.kind != 0) {
            Serial.print(message.name);
            Serial.print(" ");
        }
        Serial.println(message.value);
        last = message;
        changed = true;
    }
    if (changed) {
        drawMessage();
    }
    delay(10);
}
