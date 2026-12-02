// SPDX-License-Identifier: GPL-3.0-or-later
//
// VL53L1X - a parking radar on the screen.
//
// A round gauge shows how close the nearest object is, like a car parking sensor: empty at
// MAX_DISTANCE_MM (1 m), full when the object touches the sensor. The closer the object, the
// longer and the brighter the arc: GRAY, then LIGHT when the proximity (MAX_DISTANCE_MM minus
// the distance) passes 400 mm, then RED when it passes 700 mm. The distance is written in the
// middle, with "Proximity" below it.
//
// Beyond MAX_DISTANCE_MM, or when the sensor gives no distance (0), the gauge stays empty and
// the screen reads "---- mm" and "Out of range".
//
// The same sketch runs on every release: V1a/V1b have a 128 px screen with 16 grey levels, V1c a
// 240 px colour screen. The screen lays itself out for the panel it finds. gauge() comes first,
// so the title and the value paint over the arc.
//
// screen.begin() comes first in setup(): the V1c frame buffer is 115 200 bytes in one block, and
// it is easiest to get while the heap is still empty.
//
// If the VL53L1X does not answer, the screen says so and the sketch stops.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiScreen.h>
#include <SteamiVL53L1X.h>

constexpr uint16_t MAX_DISTANCE_MM = 1000;
constexpr uint16_t LIGHT_PROXIMITY_MM = 400;  // above this proximity, the arc turns LIGHT
constexpr uint16_t RED_PROXIMITY_MM = 700;    // above this proximity, the arc turns RED
constexpr uint32_t LOOP_MS = 50;              // pause between two frames

SteamiScreen screen;
SteamiVL53L1X sensor(Steami.wire());  // the board's internal I2C bus

// The colour of the arc for a proximity in millimetres.
SteamiRgb proximityColor(uint16_t proximity) {
    if (proximity > RED_PROXIMITY_MM) {
        return STEAMI_RED;
    }
    if (proximity > LIGHT_PROXIMITY_MM) {
        return STEAMI_LIGHT;
    }
    return STEAMI_GRAY;
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
        // Wait up to 2 s for the USB serial port so the messages below are not lost.
    }
    screen.begin();

    if (!sensor.begin()) {
        Serial.println("VL53L1X not detected. Check the internal I2C bus.");
        screen.clear();
        screen.title("RADAR");
        screen.subtitle("VL53L1X", "not detected", STEAMI_RED);
        screen.show();
        while (true) {
            delay(1000);
        }
    }

    sensor.startRanging();
    Serial.println("VL53L1X radar screen example");
}

void loop() {
    if (!sensor.dataReady()) {
        delay(5);
        return;
    }

    const uint16_t distance = sensor.distanceMm();
    const bool outOfRange = distance == 0 || distance > MAX_DISTANCE_MM;

    screen.clear();

    // The gauge first: the title and the value paint over the arc.
    if (outOfRange) {
        screen.gauge(0, 0, MAX_DISTANCE_MM, STEAMI_DARK);
    } else {
        const uint16_t proximity = MAX_DISTANCE_MM - distance;
        screen.gauge(proximity, 0, MAX_DISTANCE_MM, proximityColor(proximity));
    }

    screen.title("RADAR");

    if (outOfRange) {
        screen.value("----", "mm");
        screen.subtitle("Out of range");
    } else {
        screen.value(distance, "mm");
        screen.subtitle("Proximity");
    }

    screen.show();
    delay(LOOP_MS);
}
