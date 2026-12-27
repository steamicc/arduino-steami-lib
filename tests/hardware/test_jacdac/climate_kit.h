// SPDX-License-Identifier: GPL-3.0-or-later
// Readings of the sensors of Forward Education (Climate Action Kit, pH Sensor) for the bench tests.
// Apart from them, so that tests/native/test_jacdac_climate_bench runs it on fake modules.
#pragma once

#include <math.h>

#include "JacdacBus.h"
#include "JacdacMoistureSensor.h"
#include "JacdacPhSensor.h"
#include "JacdacSolarSensor.h"
#include "JacdacSonarSensor.h"

struct BenchReading {
    bool present;    // the module of the kit is on the bench
    bool plausible;  // its reading is in the range a working module gives
    float value;
};

/// Reads the module with this product identifier. Its services are not enough: a KittenBot Light
/// Sensor has that of the Solar Sensor, an Ultrasonic Sensor that of the Sonar Sensor. The class
/// takes the n-th module of its kind, so objects are made until one of them holds the right one.
/// The bus is started before.
template <typename Sensor>
BenchReading benchRead(uint32_t product, float (Sensor::*read)()) {
    JacdacBus::Guard guard(Jacdac);
    Jacdac.poll();
    for (size_t n = 0; n < Jacdac.deviceCount(); n++) {
        Sensor sensor(static_cast<int>(n));
        const String id = sensor.deviceId();
        for (size_t i = 0; i < Jacdac.deviceCount(); i++) {
            const JacdacDevice d = Jacdac.device(i);  // a copy: the table may change meanwhile
            char hex[2 * JACDAC_ID_SIZE + 1];
            jacdacHexId(d.id, hex);
            uint32_t told = 0;
            uint8_t len = sizeof(told);
            if (id == hex &&
                Jacdac.get(d, JACDAC_CONTROL, JACDAC_REG_PRODUCT, reinterpret_cast<uint8_t*>(&told),
                           len) &&
                len == sizeof(told) && told == product) {
                return {true, false, (sensor.*read)()};
            }
        }
    }
    return {false, false, NAN};
}

/// 0 is a true reading, in dry air.
inline BenchReading benchMoisture() {
    BenchReading r = benchRead(870361737, &JacdacMoistureSensor::moisture);
    r.plausible = r.value >= 0 && r.value <= 100;
    return r;
}

/// On the scale of pH.
inline BenchReading benchPh() {
    BenchReading r = benchRead(931094303, &JacdacPhSensor::ph);
    r.plausible = r.value >= 0 && r.value <= 14;
    return r;
}

/// In a lit room.
inline BenchReading benchSolar() {
    BenchReading r = benchRead(1005257879, &JacdacSolarSensor::lightLevel);
    r.plausible = r.value > 0 && r.value <= 100;
    return r;
}

/// With an obstacle in front.
inline BenchReading benchSonar() {
    BenchReading r = benchRead(926591985, &JacdacSonarSensor::distance);
    r.plausible = r.value > 0 && r.value < 1000;
    return r;
}
