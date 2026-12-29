// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The calls of tests/vectors/wsen_pads.json, on the C++ driver.

#include <SteamiWsenPadsCore.h>

#include <string>

#include "driver_vectors.h"

inline driver_vectors::Result wsenPadsCall(SteamiWsenPadsCore& sensor,
                                           const driver_vectors::Step& step) {
    using driver_vectors::Result;
    const std::string call = step.call;
    const auto number = [&](const char* name) {
        return static_cast<float>(driver_vectors::arg(step, name));
    };
    const auto both = [](const SteamiWsenPadsCore::ReadResult& r) {
        return Result::reading({{"pressure", r.pressure}, {"temperature", r.temperature}});
    };

    // The C++ methods do not have these arguments.
    if (driver_vectors::hasArg(step, "low_noise") ||
        (call == "power_on" && driver_vectors::hasArg(step, "odr"))) {
        return Result::unknown();
    }

    if (call == "begin")
        return Result::ok(sensor.begin());
    if (call == "device_id")
        return Result::value(sensor.deviceId());
    if (call == "read")
        return both(sensor.read());
    if (call == "read_one_shot")
        return both(sensor.readOneShot());
    if (call == "pressure_hpa")
        return Result::value(sensor.pressureHpa());
    if (call == "pressure_pa")
        return Result::value(sensor.pressurePa());
    if (call == "pressure_kpa")
        return Result::value(sensor.pressureKpa());
    if (call == "temperature")
        return Result::value(sensor.temperature());
    if (call == "data_ready")
        return Result::value(sensor.dataReady());
    if (call == "pressure_ready")
        return Result::value(sensor.pressureReady());
    if (call == "temperature_ready")
        return Result::value(sensor.temperatureReady());
    if (call == "calibrate_temperature") {
        return Result::ok(sensor.calibrateTemperature(number("ref_low"), number("measured_low"),
                                                      number("ref_high"), number("measured_high")));
    }

    if (call == "set_temp_offset") {
        sensor.setTemperatureOffset(number("offset_c"));
    } else if (call == "set_continuous") {
        sensor.setContinuous(static_cast<uint8_t>(number("odr")));
    } else if (call == "trigger_one_shot") {
        sensor.triggerOneShot();
    } else if (call == "enable_low_pass") {
        sensor.enableLowPass(driver_vectors::hasArg(step, "strong") && number("strong") == 1.0F);
    } else if (call == "disable_low_pass") {
        sensor.disableLowPass();
    } else if (call == "power_on") {
        sensor.powerOn();
    } else if (call == "power_off") {
        sensor.powerOff();
    } else if (call == "soft_reset") {
        sensor.softReset();
    } else if (call == "reboot") {
        sensor.reboot();
    } else {
        return Result::unknown();
    }
    return Result::success();
}
