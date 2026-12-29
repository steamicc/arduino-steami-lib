// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The calls of tests/vectors/bme280.json, on the C++ driver.

#include <SteamiBME280Core.h>

#include <string>

#include "driver_vectors.h"

inline driver_vectors::Result bme280Call(SteamiBME280Core& sensor,
                                         const driver_vectors::Step& step) {
    using driver_vectors::Result;
    const std::string call = step.call;
    const auto number = [&](const char* name) {
        return static_cast<float>(driver_vectors::arg(step, name));
    };
    const auto code = [&](const char* name) {
        return static_cast<uint8_t>(driver_vectors::arg(step, name));
    };
    const auto oversampling = [&](const char* name) {
        return driver_vectors::hasArg(step, name) ? code(name) : BME280_OSRS_KEEP;
    };
    const auto all = [](const SteamiBME280Core::ReadResult& r) {
        return Result::reading(
            {{"temperature", r.temperature}, {"pressure", r.pressure}, {"humidity", r.humidity}});
    };

    if (call == "begin")
        return Result::ok(sensor.begin());
    if (call == "device_id")
        return Result::value(sensor.deviceId());
    if (call == "read")
        return all(sensor.read());
    if (call == "read_one_shot")
        return all(sensor.readOneShot());
    if (call == "temperature")
        return Result::value(sensor.temperature());
    if (call == "pressure_hpa")
        return Result::value(sensor.pressureHpa());
    if (call == "humidity")
        return Result::value(sensor.humidity());
    if (call == "data_ready")
        return Result::value(sensor.dataReady());
    if (call == "temperature_ready")
        return Result::value(sensor.temperatureReady());
    if (call == "pressure_ready")
        return Result::value(sensor.pressureReady());
    if (call == "humidity_ready")
        return Result::value(sensor.humidityReady());
    if (call == "measurement_time_ms")
        return Result::value(sensor.measurementTimeMs());
    if (call == "dew_point")
        return Result::value(sensor.dewPoint());
    if (call == "dew_point_from") {
        return Result::value(
            SteamiBME280Core::dewPointFrom(number("temperature_c"), number("humidity_pct")));
    }
    if (call == "altitude") {
        if (driver_vectors::hasArg(step, "pressure_hpa")) {
            return Result::value(SteamiBME280Core::altitudeFromPressure(number("pressure_hpa"),
                                                                        number("sea_level_hpa")));
        }
        if (driver_vectors::hasArg(step, "sea_level_hpa")) {
            return Result::value(sensor.altitude(number("sea_level_hpa")));
        }
        return Result::value(sensor.altitude());
    }
    if (call == "calibrate_temperature") {
        return Result::ok(sensor.calibrateTemperature(number("ref_low"), number("measured_low"),
                                                      number("ref_high"), number("measured_high")));
    }

    if (call == "set_temp_offset") {
        sensor.setTemperatureOffset(number("offset_c"));
    } else if (call == "set_continuous") {
        if (driver_vectors::hasArg(step, "standby")) {
            sensor.setContinuous(code("standby"));
        } else {
            sensor.setContinuous();
        }
    } else if (call == "set_standby") {
        sensor.setStandby(code("standby"));
    } else if (call == "set_iir_filter") {
        sensor.setIirFilter(code("coefficient"));
    } else if (call == "set_oversampling") {
        sensor.setOversampling(oversampling("temperature"), oversampling("pressure"),
                               oversampling("humidity"));
    } else if (call == "trigger_one_shot") {
        sensor.triggerOneShot();
    } else if (call == "power_on") {
        sensor.powerOn();
    } else if (call == "power_off") {
        sensor.powerOff();
    } else if (call == "soft_reset") {
        sensor.softReset();
    } else {
        return Result::unknown();
    }
    return Result::success();
}
