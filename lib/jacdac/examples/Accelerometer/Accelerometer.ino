// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jacdac Accelerometer: prints the forces, and the gestures made with the module.
//
// Plug the module of the KittenBot Jacdac kit B into the Jacdac connector of the STeaMi board.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiJacdac.h>

struct Named {
    JacdacGesture gesture;
    const char* name;
};

const Named GESTURES[] = {
    {JacdacGesture::SHAKE, "shake"},           {JacdacGesture::TILT_LEFT, "tilt left"},
    {JacdacGesture::TILT_RIGHT, "tilt right"}, {JacdacGesture::TILT_UP, "tilt up"},
    {JacdacGesture::TILT_DOWN, "tilt down"},   {JacdacGesture::FACE_UP, "face up"},
    {JacdacGesture::FACE_DOWN, "face down"},   {JacdacGesture::FREEFALL, "free fall"},
};

JacdacAccelerometer sensor;

void setup() {
    Serial.begin(115200);  // a missing module is reported there (J01)
}

void loop() {
    const JacdacForces g = sensor.read();
    Serial.print("x: ");
    Serial.print(g.x);
    Serial.print(" y: ");
    Serial.print(g.y);
    Serial.print(" z: ");
    Serial.print(g.z);
    Serial.println(" g");
    for (const Named& known : GESTURES) {
        if (sensor.wasGesture(known.gesture)) {
            Serial.print("Gesture: ");
            Serial.println(known.name);
        }
    }
    delay(500);
}
