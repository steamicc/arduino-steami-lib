// SPDX-License-Identifier: GPL-3.0-or-later
// TiltCompensatedHeading.ino
// A heading that stays right when the board is tilted: headingWithTiltCompensation() combines
// the LIS2MDL field with the ISM330DL acceleration. It follows the convention of
// headingFlatOnly(), and equals it when the board is flat. Every 200 ms the sketch prints the
// heading, its direction, and the pitch and roll of the board.
//
// Rotate the board in every direction during the 3D calibration at start-up (about 8 s): the
// tilt compensation needs the Z axis calibrated too.

#include <Arduino.h>
#include <STeaMi.h>
#include <SteamiBoard.h>
#include <SteamiISM330DL.h>
#include <SteamiLIS2MDL.h>

SteamiLIS2MDL magnetometer(Steami.wire());  // the board's internal I2C bus
SteamiISM330DL imu(Steami.wire());          // same bus

static void stop(const char* message) {
    Serial.println(message);
    while (true) {
        delay(1000);
    }
}

// ISM330DL axes: X towards the bottom of the screen (away from the USB connector), Y to the
// left, Z to the back. Pitch > 0 when the top of the screen goes up, roll > 0 when the right
// edge does.
static void pitchRollFromAccel(float ax, float ay, float az, float& pitchDeg, float& rollDeg) {
    pitchDeg = degrees(atan2f(-ax, sqrtf(ay * ay + az * az)));
    rollDeg = degrees(atan2f(-ay, -az));
}

static void printAngle(float value) {
    // With the default C library (Newlib Nano), snprintf() does not print floats: dtostrf()
    // formats them, right-aligned on 7 characters.
    char text[16];
    dtostrf(value, 7, 2, text);
    Serial.print(text);
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {
    }

    if (!magnetometer.begin()) {
        stop("LIS2MDL not detected. Check the internal I2C bus.");
    }
    if (!imu.begin()) {
        stop("ISM330DL not detected. Check the internal I2C bus.");
    }

    Serial.println("Tilt-compensated heading example");
    Serial.println("This example uses LIS2MDL + ISM330DL.");
    Serial.println("Rotate the board in all directions for 3D magnetometer calibration.");
    Serial.println();

    if (!magnetometer.calibrateMinmax3d(400, 20)) {
        Serial.println("Read error: calibration not changed.");
    } else if (magnetometer.unturnedAxis() != '\0') {
        Serial.println("An axis was not turned enough: reset the board and try again.");
    } else {
        Serial.println("Calibration done.");
    }
    magnetometer.setHeadingFilter(0.2f);
    Serial.println();
}

void loop() {
    SteamiISM330DL::Vector3 accel{};
    if (!imu.accelerationG(accel)) {
        Serial.println("ISM330DL read error.");
        delay(200);
        return;
    }

    float heading = magnetometer.headingWithTiltCompensation(Vec3f{accel.x, accel.y, accel.z});
    float pitchDeg = 0.0f;
    float rollDeg = 0.0f;
    pitchRollFromAccel(accel.x, accel.y, accel.z, pitchDeg, rollDeg);
    const char* direction = magnetometer.directionLabel(heading);

    Serial.print("Heading=");
    printAngle(heading);
    Serial.print(" deg  Dir=");
    Serial.print(direction);
    Serial.print("  Pitch=");
    printAngle(pitchDeg);
    Serial.print(" deg  Roll=");
    printAngle(rollDeg);
    Serial.println(" deg");

    delay(200);
}
