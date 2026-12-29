// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The calls of tests/vectors/vl53l1x.json, on the C++ driver.

#include <SteamiVL53L1XCore.h>

#include <string>

#include "driver_vectors.h"

inline driver_vectors::Result vl53l1xCall(SteamiVL53L1XCore& sensor,
                                          const driver_vectors::Step& step) {
    using driver_vectors::Result;
    const std::string call = step.call;

    if (call == "begin")
        return Result::ok(sensor.begin());
    if (call == "device_id")
        return Result::value(sensor.deviceId());
    if (call == "distance_mm") {
        uint16_t distance;
        return sensor.distanceMm(distance) ? Result::value(distance) : Result::ok(false);
    }
    if (call == "read")
        return Result::value(sensor.read());
    if (call == "range_status")
        return Result::value(sensor.rangeStatus());
    if (call == "data_ready")
        return Result::value(sensor.dataReady());
    if (call == "set_continuous") {
        using Mode = SteamiVL53L1XCore::DistanceMode;
        const auto number = [&](const char* name, uint16_t byDefault) {
            return driver_vectors::hasArg(step, name)
                       ? static_cast<uint16_t>(driver_vectors::arg(step, name))
                       : byDefault;
        };
        const bool isShort = driver_vectors::hasArg(step, "mode") &&
                             std::string(driver_vectors::argText(step, "mode")) == "short";
        return Result::ok(sensor.setContinuous(number("budget_ms", 100), number("period_ms", 0),
                                               isShort ? Mode::SHORT : Mode::LONG));
    }

    if (call == "start_ranging") {
        sensor.startRanging();
    } else if (call == "stop_ranging") {
        sensor.stopRanging();
    } else if (call == "power_on") {
        sensor.powerOn();
    } else if (call == "power_off") {
        sensor.powerOff();
    } else if (call == "reset") {
        sensor.reset();
    } else {
        return Result::unknown();
    }
    return Result::success();
}
