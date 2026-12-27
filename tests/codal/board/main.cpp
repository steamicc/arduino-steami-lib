// SPDX-License-Identifier: GPL-3.0-or-later

// The second program of `make codal-build`: the same code on every STeaMi. The board finds its
// release (V1a, V1b, V1c), and each quantity comes from the chip that this release has. The screen
// shows one widget after the other, the serial port prints the measures.

#include <AbstractButton.h>
#include <CodalComponent.h>
#include <CodalFiber.h>
#include <MessageBus.h>
#include <STeaMi.h>
#include <SteamiAccelerometer.h>
#include <SteamiBattery.h>
#include <SteamiBoard.h>
#include <SteamiButtonEvents.h>
#include <SteamiCompass.h>
#include <SteamiDistance.h>
#include <SteamiEvents.h>
#include <SteamiHumidity.h>
#include <SteamiLed.h>
#include <SteamiLight.h>
#include <SteamiMicrophone.h>
#include <SteamiPressure.h>
#include <SteamiScreen.h>
#include <SteamiTemperature.h>
#include <Timer.h>

#include <cstdio>

codal::STeaMi steami;

SteamiTemperature temperature;
SteamiHumidity humidity;
SteamiPressure pressure;
SteamiLight light;
SteamiDistance distance;
SteamiAccelerometer accelerometer;
SteamiBattery battery;
SteamiCompass compass;
SteamiMicrophone microphone;
SteamiScreen screen;
SteamiHistory<30> history;
SteamiLed led;
SteamiButtonEvents buttons;

// The distance and the battery have their own fiber: it asks the board for its chips while the main
// one does the same.
static int lastDistance = 0;
static unsigned lastPercent = 0;

static void measureSlowly() {
    printf("FIBER sees a %s\r\n", Steami.releaseName());
    while (true) {
        lastDistance = distance.read();
        lastPercent = battery.percent();
        steami.sleep(500);
    }
}

static const struct {
    uint16_t source;
    const char* name;
} kButtons[] = {{DEVICE_ID_BUTTON_A, "A"},        {DEVICE_ID_BUTTON_B, "B"},
                {STEAMI_ID_BUTTON_MENU, "MENU"},  {DEVICE_ID_BUTTON_UP, "UP"},
                {DEVICE_ID_BUTTON_DOWN, "DOWN"},  {DEVICE_ID_BUTTON_LEFT, "LEFT"},
                {DEVICE_ID_BUTTON_RIGHT, "RIGHT"}};

// A, B and MENU light the red, green and blue LED while they are held.
static void onButton(codal::Event event) {
    const bool down = event.value == DEVICE_BUTTON_EVT_DOWN;
    for (unsigned i = 0; i < 7; i++) {
        if (kButtons[i].source != event.source) {
            continue;
        }
        printf("BUTTON %s %s\r\n", kButtons[i].name, down ? "pressed" : "released");
        if (i < 3) {
            const auto color = static_cast<SteamiLed::Color>(i);
            down ? led.on(color) : led.off(color);
        }
    }
}

static void startButtons() {
    for (const auto& button : kButtons) {
        for (const uint16_t value : {DEVICE_BUTTON_EVT_DOWN, DEVICE_BUTTON_EVT_UP}) {
            codal::EventModel::defaultEventBus->listen(button.source, value, onButton);
        }
    }
    printf("BUTTONS startEvents: %d\r\n", buttons.startEvents());
}

// One short flash of each color.
static void showLed() {
    for (const auto color : {SteamiLed::RED, SteamiLed::GREEN, SteamiLed::BLUE}) {
        led.toggle(color);
        steami.sleep(200);
        led.toggle(color);
    }
}

// One widget after the other, 3 s each.
static void draw(unsigned page, float celsius, float percent, float hpa) {
    static const char* const items[] = {"Temperature", "Distance", "Compass", "Battery"};
    screen.clear();
    switch (page) {
        case 0:
            screen.title(Steami.releaseName());
            screen.value(celsius, "C");
            screen.subtitle(temperature.chip());
            break;
        case 1:
            screen.title("Comfort");
            screen.value(celsius, "C", SteamiAt::W, "TEMP");
            screen.value(percent, "%", SteamiAt::E, "HUM");
            screen.subtitle(pressure.chip());
            break;
        case 2:
            screen.gauge(lastDistance, 0, 500);
            screen.title("Distance");
            screen.value(lastDistance, "mm");
            break;
        case 3:
            screen.title("Pressure");
            screen.graph(history, hpa - 1, hpa + 1);
            break;
        case 4:
            screen.compass(compass.heading());
            break;
        case 5:
            screen.menu(items, 1);
            break;
        default:
            screen.face(SteamiFace::HAPPY);
            break;
    }
    screen.show();
}

int main() {
    steami.init();
    steami.serial.init(115200);

    // Both fibers ask for the release: only one looks for it, and the other waits.
    codal::create_fiber(measureSlowly);
    const auto start = codal::system_timer_current_time();
    const bool known = Steami.begin();
    printf("BOARD %s  known %d  revision %d  %u ms\r\n", Steami.releaseName(), known,
           static_cast<int>(Steami.revision()),
           static_cast<unsigned>(codal::system_timer_current_time() - start));

    // On a V1c, there is no light sensor: one message, and the program goes on.
    if (!light.begin()) {
        printf("LIGHT %s\r\n", light.error());
    }
    printf("DISPLAY %s  %d x %d\r\n", screen.begin() ? "ready" : screen.error(), screen.width(),
           screen.height());

    screen.clear();
    screen.scroll("STeaMi CODAL", 20);
    showLed();
    startButtons();

    for (unsigned turn = 0;; turn++) {
        const float celsius = temperature.read();
        const float percent = humidity.read();
        const float hpa = pressure.read();
        const auto g = accelerometer.read();
        printf("%s %.2f C  %.1f %%  %s %.2f hPa  %.2f %.2f %.2f g  %d mm  battery %u %%\r\n",
               temperature.chip(), celsius, percent, pressure.chip(), hpa, g.x, g.y, g.z,
               lastDistance, lastPercent);
        if (light.isAvailable()) {
            printf("LIGHT %.0f\r\n", static_cast<double>(light.read()));
        }
        const float level = microphone.read();
        printf("SOUND %.1f dB  %.0f Hz\r\n", static_cast<double>(level),
               static_cast<double>(microphone.frequency()));
        history.add(hpa);
        draw(turn / 3 % 7, celsius, percent, hpa);
        if (turn == 2) {
            Steami.printInfo();
        }
        steami.sleep(1000);
    }
}
