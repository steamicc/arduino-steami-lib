// SPDX-License-Identifier: GPL-3.0-or-later

// The second program of `make codal-build`: the same code on every STeaMi. The board finds its
// release (V1a, V1b, V1c), and each quantity comes from the chip that this release has. The display
// shows the measures, the serial port prints them.

#include <AbstractButton.h>
#include <CodalComponent.h>
#include <CodalFiber.h>
#include <MessageBus.h>
#include <STeaMi.h>
#include <SteamiAccelerometer.h>
#include <SteamiBattery.h>
#include <SteamiBoard.h>
#include <SteamiButtonEvents.h>
#include <SteamiDisplay.h>
#include <SteamiDistance.h>
#include <SteamiEvents.h>
#include <SteamiHumidity.h>
#include <SteamiLed.h>
#include <SteamiLight.h>
#include <SteamiPressure.h>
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
SteamiDisplay display;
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

static void centered(const char* text, int16_t y, SteamiRgb color, uint8_t scale) {
    display.text(text, display.centerX() - display.textWidth(text, scale) / 2, y, color, scale);
}

static void draw(float celsius, float percent, float hpa) {
    char line[24];
    const int16_t step = display.height() / 6;
    const uint8_t scale = display.height() / 120;
    display.clear(STEAMI_BLACK);
    centered(Steami.releaseName(), step, STEAMI_WHITE, scale);
    snprintf(line, sizeof(line), "%.1f C", celsius);
    centered(line, 2 * step, STEAMI_WHITE, scale);
    snprintf(line, sizeof(line), "%.0f %%", percent);
    centered(line, 3 * step, STEAMI_WHITE, scale);
    snprintf(line, sizeof(line), "%.0f hPa", hpa);
    centered(line, 4 * step, STEAMI_WHITE, scale);
    display.show();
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
    printf("DISPLAY %s  %d x %d\r\n", display.begin() ? "ready" : display.error(), display.width(),
           display.height());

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
        draw(celsius, percent, hpa);
        if (turn == 2) {
            Steami.printInfo();
        }
        steami.sleep(1000);
    }
}
