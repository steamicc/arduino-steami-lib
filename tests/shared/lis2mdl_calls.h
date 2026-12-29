// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The calls of tests/vectors/lis2mdl.json, on the C++ driver.

#include <SteamiLIS2MDLCore.h>

#include <string>

#include "driver_vectors.h"

inline driver_vectors::Result lis2mdlCall(SteamiLIS2MDLCore& sensor,
                                          const driver_vectors::Step& step) {
    using driver_vectors::argText;
    using driver_vectors::hasArg;
    using driver_vectors::Result;
    const std::string call = step.call;
    const auto number = [&](const char* name) {
        return static_cast<float>(driver_vectors::arg(step, name));
    };
    const auto integer = [&](const char* name) {
        return static_cast<int>(driver_vectors::arg(step, name));
    };
    const auto flag = [&](const char* name, bool byDefault = false) {
        return hasArg(step, name) ? driver_vectors::arg(step, name) != 0 : byDefault;
    };
    const auto axes = [](const auto& v) {
        return Result::reading({{"x", static_cast<double>(v.x)},
                                {"y", static_cast<double>(v.y)},
                                {"z", static_cast<double>(v.z)}});
    };

    if (call == "begin")
        return Result::ok(sensor.begin());
    if (call == "device_id")
        return Result::value(sensor.deviceId());

    if (call == "magnetic_field" || call == "magnetic_field_raw") {
        MagneticField field;
        return sensor.magneticField(field) ? axes(field) : Result::ok(false);
    }
    if (call == "magnetic_field_ut")
        return axes(sensor.magneticFieldUt());
    if (call == "calibrated_field")
        return axes(sensor.calibratedField());
    if (call == "magnitude_ut")
        return Result::value(sensor.magnitudeUt());
    if (call == "read_one_shot") {
        MagneticField field;
        return sensor.readOneShot(field) ? axes(field) : Result::ok(false);
    }
    if (call == "read_hw_offsets")
        return axes(sensor.readHwOffsets());
    if (call == "temperature")
        return Result::value(sensor.temperature());
    if (call == "read_temperature_raw") {
        int16_t raw;
        return sensor.readTemperatureRaw(raw) ? Result::value(raw) : Result::ok(false);
    }
    if (call == "data_ready")
        return Result::value(sensor.dataReady());
    if (call == "read_int_source")
        return Result::value(sensor.readIntSource());

    if (call == "is_idle")
        return Result::value(sensor.isIdle());
    if (call == "get_mode")
        return Result::label(sensor.getMode());
    if (call == "set_mode")
        return Result::ok(sensor.setMode(argText(step, "mode")));
    if (call == "power_on") {
        return Result::ok(hasArg(step, "mode") ? sensor.powerOn(argText(step, "mode"))
                                               : sensor.powerOn());
    }
    if (call == "set_odr")
        return Result::ok(sensor.setOdr(integer("hz")));
    if (call == "set_continuous") {
        return Result::ok(hasArg(step, "hz") ? sensor.setContinuous(integer("hz"))
                                             : sensor.setContinuous());
    }

    if (call == "calibrate_temperature") {
        return Result::ok(sensor.calibrateTemperature(number("ref_low"), number("measured_low"),
                                                      number("ref_high"), number("measured_high")));
    }
    if (call == "calibrate_minmax_2d")
        return Result::ok(sensor.calibrateMinmax2d(integer("samples"), integer("delay_ms")));
    if (call == "calibrate_minmax_3d")
        return Result::ok(sensor.calibrateMinmax3d(integer("samples"), integer("delay_ms")));
    if (call == "calibrate_apply")
        return axes(sensor.calibrateApply(number("x"), number("y"), number("z")));
    if (call == "read_calibration") {
        const MagCalibration c = sensor.readCalibration();
        return Result::reading({{"x_off", c.xOff},
                                {"y_off", c.yOff},
                                {"z_off", c.zOff},
                                {"x_scale", c.xScale},
                                {"y_scale", c.yScale},
                                {"z_scale", c.zScale}});
    }
    if (call == "unturned_axis") {
        const char axis = sensor.unturnedAxis(flag("flat"));
        return Result::label(axis == '\0' ? "" : std::string(1, axis));
    }

    if (call == "heading_flat_only")
        return Result::value(sensor.headingFlatOnly());
    if (call == "heading_from_vectors") {
        return Result::value(sensor.headingFromVectors(number("x"), number("y"), number("z"),
                                                       flag("calibrated", true)));
    }
    if (call == "heading_from_vectors_tilt") {
        return Result::value(sensor.headingFromVectorsTilt(number("x"), number("y"), number("z"),
                                                           number("ax"), number("ay"), number("az"),
                                                           flag("calibrated", true)));
    }
    if (call == "direction_label") {
        return Result::label(hasArg(step, "angle") ? sensor.directionLabel(number("angle"))
                                                   : sensor.directionLabel());
    }

    if (call == "set_temp_offset") {
        sensor.setTemperatureOffset(number("offset_c"));
    } else if (call == "trigger_one_shot") {
        sensor.triggerOneShot();
    } else if (call == "power_off") {
        sensor.powerOff();
    } else if (call == "soft_reset") {
        sensor.softReset();
    } else if (call == "reboot") {
        sensor.reboot();
    } else if (call == "set_low_power") {
        sensor.setLowPower(flag("enabled"));
    } else if (call == "set_low_pass") {
        sensor.setLowPass(flag("enabled"));
    } else if (call == "set_offset_cancellation") {
        sensor.setOffsetCancellation(flag("enabled"), flag("oneshot"));
    } else if (call == "set_bdu") {
        sensor.setBdu(flag("enable", true));
    } else if (call == "set_endianness") {
        sensor.setEndianness(flag("big_endian"));
    } else if (call == "use_spi_4wire") {
        sensor.useSpi4wire(flag("enable"));
    } else if (call == "set_hw_offsets") {
        sensor.setHwOffsets(integer("x"), integer("y"), integer("z"));
    } else if (call == "set_calibrate_step") {
        sensor.setCalibrateStep(number("xoff"), number("yoff"), number("zoff"), number("xscale"),
                                number("yscale"), number("zscale"));
    } else if (call == "calibrate_reset") {
        sensor.calibrateReset();
    } else if (call == "set_heading_offset") {
        sensor.setHeadingOffset(number("deg"));
    } else if (call == "set_declination") {
        sensor.setDeclination(number("deg"));
    } else if (call == "set_heading_filter") {
        sensor.setHeadingFilter(number("alpha"));
    } else {
        return Result::unknown();
    }
    return Result::success();
}
