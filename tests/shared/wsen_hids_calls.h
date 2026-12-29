// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The calls of tests/vectors/wsen_hids.json, on the C++ driver.

#include <SteamiWsenHidsCore.h>

#include <string>

#include "driver_vectors.h"

inline driver_vectors::Result wsenHidsCall(SteamiWsenHidsCore& sensor,
                                           const driver_vectors::Step& step) {
    using driver_vectors::Result;
    const std::string call = step.call;
    const auto number = [&](const char* name) {
        return static_cast<float>(driver_vectors::arg(step, name));
    };
    const auto code = [&](const char* name) {
        return static_cast<uint8_t>(driver_vectors::arg(step, name));
    };
    const auto flag = [&](const char* name) { return driver_vectors::arg(step, name) == 1.0; };
    const auto both = [](const SteamiWsenHidsCore::ReadResult& r) {
        return Result::reading({{"humidity", r.humidity}, {"temperature", r.temperature}});
    };

    if (call == "begin")
        return Result::ok(sensor.begin());
    if (call == "device_id")
        return Result::value(sensor.deviceId());
    if (call == "read")
        return both(sensor.read());
    if (call == "read_one_shot")
        return both(sensor.readOneShot());
    if (call == "humidity")
        return Result::value(sensor.humidity());
    if (call == "temperature")
        return Result::value(sensor.temperature());
    if (call == "data_ready")
        return Result::value(sensor.dataReady());
    if (call == "humidity_ready")
        return Result::value(sensor.humidityReady());
    if (call == "temperature_ready")
        return Result::value(sensor.temperatureReady());
    if (call == "calibrate_temperature") {
        return Result::ok(sensor.calibrateTemperature(number("ref_low"), number("measured_low"),
                                                      number("ref_high"), number("measured_high")));
    }

    if (call == "set_temp_offset") {
        sensor.setTemperatureOffset(number("offset_c"));
    } else if (call == "set_continuous") {
        return Result::ok(sensor.setContinuous(code("odr")));
    } else if (call == "set_one_shot_mode") {
        sensor.setOneShotMode();
    } else if (call == "trigger_one_shot") {
        sensor.triggerOneShot();
    } else if (call == "set_average") {
        sensor.setAveraging(code("avg_h"), code("avg_t"));
    } else if (call == "enable_bdu") {
        sensor.enableBdu(flag("enabled"));
    } else if (call == "enable_heater") {
        sensor.enableHeater(flag("enabled"));
    } else if (call == "power_on") {
        sensor.powerOn();
    } else if (call == "power_off") {
        sensor.powerOff();
    } else if (call == "reboot") {
        sensor.reboot();
    } else {
        return Result::unknown();
    }
    return Result::success();
}
