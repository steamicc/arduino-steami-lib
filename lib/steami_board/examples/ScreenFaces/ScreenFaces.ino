// SPDX-License-Identifier: GPL-3.0-or-later
//
// STeaMi Board - cycle through the sixteen built-in faces, one per second, alone on the screen
// (mockup 08 of the tutorials, 08_smiley_happy_ref.png and the others). The first lap shows them
// full size; the next one compact (smaller and a little higher, to leave room for a title and a
// subtitle); then the laps alternate. The same example as MicroPython's face_gallery.py, with
// the same lines on Serial.
//
// The same sketch runs on every release: V1a/V1b have a 128 px screen with 16 grey levels, V1c a
// 240 px colour screen. The faces are drawn in their default colour, the yellow of the idle eyes.
//
// screen.begin() comes first in setup(): the V1c frame buffer is 115 200 bytes in one block, and
// it is easiest to get while the heap is still empty.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiScreen.h>

SteamiScreen screen;

const SteamiFace FACES[] = {
    SteamiFace::HAPPY, SteamiFace::SAD,  SteamiFace::SURPRISED, SteamiFace::SLEEPING,
    SteamiFace::ANGRY, SteamiFace::LOVE, SteamiFace::SKULL,     SteamiFace::NEUTRAL,
    SteamiFace::WINK,  SteamiFace::JOY,  SteamiFace::SILLY,     SteamiFace::CONFUSED,
    SteamiFace::COOL,  SteamiFace::YES,  SteamiFace::NO,        SteamiFace::HEART};
const char* const LABELS[] = {"HAPPY", "SAD",     "SURPRISED", "SLEEPING", "ANGRY", "LOVE",
                              "SKULL", "NEUTRAL", "WINK",      "JOY",      "SILLY", "CONFUSED",
                              "COOL",  "YES",     "NO",        "HEART"};
const int COUNT = sizeof(FACES) / sizeof(FACES[0]);

bool compact = true;  // switched at the start of each lap: the first lap is full size

void setup() {
    Serial.begin(115200);  // the screen reports its errors here
    screen.begin();
}

void loop() {
    compact = !compact;
    for (int i = 0; i < COUNT; i++) {
        screen.clear();
        screen.face(FACES[i], compact);
        screen.show();
        Serial.print("Showing face: ");
        Serial.print(LABELS[i]);
        Serial.print(" Compact: ");
        Serial.println(compact ? "True" : "False");
        delay(1000);
    }
}
