// SPDX-License-Identifier: GPL-3.0-or-later
//
// ColorLamp — show the dominant colour of an object held near the APDS9960.
//
// The sketch first calibrates the ambient room light (leave the sensor
// uncovered), then shows on the board screen the dominant colour (RED,
// GREEN, BLUE, MIXED or DARK) and the raw R/G/B/C values in a 2x2 grid.
// The background is a grey that follows the ambient light, with black text
// on a light background and white text on a dark one.
//
// The screen is SteamiScreen, so the drawing works on the SSD1327 OLED
// (V1a/V1b) and on the round GC9A01 TFT (V1c). The APDS-9960 itself is only
// on V1a/V1b. The layout is given in 128 px units and scaled to the panel
// width by scaled().
//
// screen.begin() comes first in setup(): the V1c frame buffer is 115 200
// bytes in one block, and it is easiest to get while the heap is still
// empty.
//
// Open the serial monitor at 115200 baud.

#include <STeaMi.h>
#include <SteamiAPDS9960.h>
#include <SteamiBoard.h>
#include <SteamiScreen.h>

SteamiScreen screen;
SteamiAPDS9960 sensor(Steami.wire());  // the board's internal I2C bus

// Layout constants (rows and columns in 128 px units)
static const uint16_t MIN_CLEAR = 10;
static const uint16_t DOMINANCE_THRESHOLD = 3;  // prevents colour flickering
static const int16_t TITLE_Y = 24;
static const int16_t COLOR_Y = 40;
static const int16_t GRID_ROW1_Y = 70;
static const int16_t GRID_ROW2_Y = 90;
static const int16_t GRID_COL1_X = 20;
static const int16_t GRID_COL2_X = 72;

// Calibration constants
static const int16_t CALIB_TEXT1_Y = 54;
static const int16_t CALIB_TEXT2_Y = 74;
static const uint16_t CALIB_SAMPLES = 30;
static const uint32_t CALIB_DELAY_MS = 100;
static const uint32_t CALIB_BUFFER_DIVISOR = 10;

static const uint32_t REFRESH_PERIOD_MS = 100;  // slow enough to read the text

uint32_t maxClearLimit = 1;

// A length in 128 px units, in pixels of this panel (truncated toward zero).
int16_t scaled(int16_t v128) {
    return static_cast<int16_t>(static_cast<int32_t>(v128) * screen.width() / 128);
}

// Text with its top left at (x, y), in 128 px units.
void textAt(const char* s, int16_t x, int16_t y, SteamiRgb c) {
    screen.text(s, scaled(x), scaled(y), c);
}

// Text centred horizontally, its top at row y (128 px units).
void textCentered(const char* s, int16_t y, SteamiRgb c) {
    int16_t x = screen.width() / 2 - screen.textWidth(s) / 2;
    screen.text(s, x, scaled(y), c);
}

const char* dominantName(uint16_t c, uint16_t r, uint16_t g, uint16_t b) {
    if (c <= MIN_CLEAR)
        return "DARK";
    if (r > g + DOMINANCE_THRESHOLD && r > b + DOMINANCE_THRESHOLD)
        return "RED";
    if (g > r + DOMINANCE_THRESHOLD && g > b + DOMINANCE_THRESHOLD)
        return "GREEN";
    if (b > r + DOMINANCE_THRESHOLD && b > g + DOMINANCE_THRESHOLD)
        return "BLUE";
    return "MIXED";
}

void calibrate() {
    Serial.println("Calibrating ambient light... Leave the sensor uncovered.");
    screen.clear();
    textCentered("Calibrating...", CALIB_TEXT1_Y, STEAMI_WHITE);
    textCentered("Do not cover", CALIB_TEXT2_Y, STEAMI_WHITE);
    screen.show();

    // Average several samples for better robustness against noise
    uint32_t total = 0;
    uint16_t count = 0;
    for (uint16_t i = 0; i < CALIB_SAMPLES; i++) {
        uint16_t clear = 0;
        if (sensor.ambientLight(clear)) {
            total += clear;
            count++;
        }
        delay(CALIB_DELAY_MS);
    }

    uint32_t average = count > 0 ? total / count : 0;

    // A small buffer above the average so the background does not max out too easily
    maxClearLimit = average + average / CALIB_BUFFER_DIVISOR;
    if (maxClearLimit == 0)
        maxClearLimit = 1;  // prevents a division by zero in very low light

    Serial.print("Calibration complete. Limit set to: ");
    Serial.println(maxClearLimit);
    delay(500);
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000)
        ;

    screen.begin();

    if (!sensor.begin()) {
        Serial.println("APDS9960 not detected.");
        screen.clear();
        textCentered("APDS9960", CALIB_TEXT1_Y, STEAMI_WHITE);
        textCentered("not detected", CALIB_TEXT2_Y, STEAMI_WHITE);
        screen.show();
        while (true)
            delay(1000);
    }

    sensor.enableLightSensor(false);

    Serial.println("=======================");
    Serial.println("      Color Lamp       ");
    Serial.println("=======================");

    calibrate();
}

void loop() {
    uint16_t c = 0;
    uint16_t r = 0;
    uint16_t g = 0;
    uint16_t b = 0;

    bool ok =
        sensor.ambientLight(c) && sensor.redLight(r) && sensor.greenLight(g) && sensor.blueLight(b);

    if (!ok) {
        Serial.println("Light read failed.");
        delay(REFRESH_PERIOD_MS);
        return;
    }

    // Background grey level (0 to 15) from the clear channel
    uint32_t clamped = c < maxClearLimit ? c : maxClearLimit;
    if (clamped < MIN_CLEAR)
        clamped = MIN_CLEAR;
    uint32_t level = clamped * 15 / maxClearLimit;
    uint8_t bgLevel = static_cast<uint8_t>(level > 15 ? 15 : level);

    // Dark text on a light background, and the other way round
    SteamiRgb textColor = bgLevel > 7 ? STEAMI_BLACK : STEAMI_WHITE;

    screen.clear(SteamiRgb::gray(bgLevel));

    textCentered("Dominant:", TITLE_Y, textColor);
    textCentered(dominantName(c, r, g, b), COLOR_Y, textColor);

    // Raw RGBC values in a 2x2 grid
    char line[12];
    snprintf(line, sizeof(line), "R:%u", static_cast<unsigned>(r));
    textAt(line, GRID_COL1_X, GRID_ROW1_Y, textColor);
    snprintf(line, sizeof(line), "G:%u", static_cast<unsigned>(g));
    textAt(line, GRID_COL2_X, GRID_ROW1_Y, textColor);
    snprintf(line, sizeof(line), "B:%u", static_cast<unsigned>(b));
    textAt(line, GRID_COL1_X, GRID_ROW2_Y, textColor);
    snprintf(line, sizeof(line), "C:%u", static_cast<unsigned>(c));
    textAt(line, GRID_COL2_X, GRID_ROW2_Y, textColor);

    screen.show();
    delay(REFRESH_PERIOD_MS);
}
