// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The calls of tests/vectors/ism330dl.json, on the C++ driver.

#include <SteamiISM330DLCore.h>

#include <string>

#include "driver_vectors.h"

inline driver_vectors::Result ism330dlCall(SteamiISM330DLCore& sensor,
                                           const driver_vectors::Step& step) {
    using driver_vectors::Result;
    using Core = SteamiISM330DLCore;
    const std::string call = step.call;
    // A missing number is 0, the default value of setAccelOffset().
    const auto number = [&](const char* name) {
        return driver_vectors::hasArg(step, name)
                   ? static_cast<float>(driver_vectors::arg(step, name))
                   : 0.0F;
    };
    const auto axes = [](bool done, const auto& v) {
        return done ? Result::reading({{"x", static_cast<double>(v.x)},
                                       {"y", static_cast<double>(v.y)},
                                       {"z", static_cast<double>(v.z)}})
                    : Result::ok(false);
    };

    Core::RawVector raw{};
    Core::Vector3 vector{};
    if (call == "begin")
        return Result::ok(sensor.begin());
    if (call == "device_id")
        return Result::value(sensor.deviceId());
    if (call == "check_device")
        return Result::ok(sensor.isConnected());
    if (call == "soft_reset")
        return Result::ok(sensor.softReset());
    if (call == "power_on")
        return Result::ok(sensor.powerOn());
    if (call == "power_off")
        return Result::ok(sensor.powerOff());
    if (call == "configure_accel") {
        return Result::ok(sensor.configureAccel(static_cast<Core::AccelOdr>(number("odr")),
                                                static_cast<Core::AccelScale>(number("scale"))));
    }
    if (call == "configure_gyro") {
        return Result::ok(sensor.configureGyro(static_cast<Core::GyroOdr>(number("odr")),
                                               static_cast<Core::GyroScale>(number("scale"))));
    }

    if (call == "acceleration_raw") {
        const bool done = sensor.accelerationRaw(raw);
        return axes(done, raw);
    }
    if (call == "gyroscope_raw") {
        const bool done = sensor.gyroscopeRaw(raw);
        return axes(done, raw);
    }
    if (call == "acceleration_g") {
        const bool done = sensor.accelerationG(vector);
        return axes(done, vector);
    }
    if (call == "acceleration_ms2") {
        const bool done = sensor.accelerationMs2(vector);
        return axes(done, vector);
    }
    if (call == "gyroscope_dps") {
        const bool done = sensor.gyroscopeDps(vector);
        return axes(done, vector);
    }
    if (call == "gyroscope_rads") {
        const bool done = sensor.gyroscopeRads(vector);
        return axes(done, vector);
    }
    if (call == "get_accel_offset")
        return axes(true, sensor.accelOffset());
    if (call == "temperature_raw") {
        int16_t value = 0;
        return sensor.temperatureRaw(value) ? Result::value(value) : Result::ok(false);
    }
    if (call == "temperature") {
        float value = 0.0F;
        return sensor.temperature(value) ? Result::value(value) : Result::ok(false);
    }
    if (call == "calibrate_temperature") {
        return Result::ok(sensor.calibrateTemperature(number("ref_low"), number("measured_low"),
                                                      number("ref_high"), number("measured_high")));
    }

    if (call == "orientation") {
        Core::Orientation value{};
        return sensor.orientation(value) ? Result::label(Core::orientationToString(value))
                                         : Result::ok(false);
    }
    if (call == "motion") {
        Core::Motion value{};
        if (!sensor.motion(value)) {
            return Result::ok(false);
        }
        Result result = Result::reading({{"value", value.value}});
        result.text = Core::motionToString(value.type);
        return result;
    }

    if (call == "accel_ready")
        return Result::value(sensor.accelReady());
    if (call == "gyro_ready")
        return Result::value(sensor.gyroReady());
    if (call == "temperature_ready")
        return Result::value(sensor.temperatureReady());
    if (call == "data_ready")
        return Result::value(sensor.dataReady());

    if (call == "set_accel_offset") {
        sensor.setAccelOffset(number("ox"), number("oy"), number("oz"));
    } else if (call == "set_temp_offset") {
        sensor.setTemperatureOffset(number("offset_c"));
    } else {
        return Result::unknown();
    }
    return Result::success();
}
