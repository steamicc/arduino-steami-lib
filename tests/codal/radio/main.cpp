// SPDX-License-Identifier: GPL-3.0-or-later

// The third program of `make codal-build`: the radio, between two STeaMi. Any board that runs
// steami.Radio (MicroPython) or SteamiRadio (Arduino) answers as well.
//
// Every 3 s it sends the text "hello N" then the value n = N, and it advertises N all the time. The
// serial port gives what comes from the others: messages, and the boards heard every 5 s.

#include <CodalFiber.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiRadio.h>
#include <SteamiScreen.h>
#include <Timer.h>

#include <cstdio>
#include <string>

codal::STeaMi steami;
static SteamiRadio radio;
static SteamiScreen screen;

static void sendAlways() {
    for (int n = 1;; n++) {
        const bool text = radio.send("hello " + std::to_string(n));
        const bool value = radio.sendValue("n", n);
        radio.advertise(n);
        printf("SENT %d: %s %s\r\n", n, text ? "text" : "TEXT LOST",
               value ? "value" : "VALUE LOST");
        steami.sleep(3000);
    }
}

static void listBoards() {
    SteamiString names[SteamiRadio::MAX_DEVICES];
    const int n = radio.devices(names, SteamiRadio::MAX_DEVICES, "STeaMi-");
    printf("BOARDS %d", n);
    for (int i = 0; i < n; i++) {
        printf("  %s %d dBm value %d", names[i].c_str(), radio.rssi(names[i]),
               radio.value(names[i]));
    }
    printf("\r\n");
}

int main() {
    steami.init();
    steami.serial.init(115200);
    steami.sleep(500);

    const bool ok = radio.begin();
    printf("RADIO %s %s\r\n", ok ? radio.name().c_str() : "FAILED", radio.error());
    screen.begin();
    screen.title("RADIO");
    screen.subtitle(ok ? radio.name().c_str() : "no radio");
    screen.show();
    radio.showActivity(screen);
    radio.listen();
    codal::create_fiber(sendAlways);

    uint32_t boards = steamiMillis();
    SteamiRadioMessage m;
    while (true) {
        while (radio.receive(m)) {
            printf("RECEIVED from %s: %s \"%s\" kind %u\r\n", m.sender.c_str(), m.name.c_str(),
                   m.value.c_str(), static_cast<unsigned>(m.kind));
        }
        if (steamiMillis() - boards >= 5000) {
            boards += 5000;
            listBoards();
        }
        steami.sleep(5);
    }
}
