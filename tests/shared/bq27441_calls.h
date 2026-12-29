// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The calls of tests/vectors/bq27441.json, on the C++ driver.

#include <SteamiBQ27441.h>

#include <string>

#include "driver_vectors.h"

inline driver_vectors::Result bq27441Call(SteamiBQ27441& gauge, const driver_vectors::Step& step) {
    using driver_vectors::Result;
    using Gauge = SteamiBQ27441;
    const std::string call = step.call;
    const auto number = [&](const char* name, int missing = 0) {
        return driver_vectors::hasArg(step, name)
                   ? static_cast<int>(driver_vectors::arg(step, name))
                   : missing;
    };

    if (call == "begin")
        return Result::ok(gauge.begin());
    if (call == "device_id")
        return Result::value(gauge.deviceId());
    if (call == "voltage_mv")
        return Result::value(gauge.voltageMv());
    if (call == "current_average")
        return Result::value(gauge.currentAverage());
    if (call == "current") {
        return Result::value(
            gauge.current(static_cast<Gauge::CurrentMeasureType>(number("current_measure_type"))));
    }
    if (call == "power")
        return Result::value(gauge.power());
    if (call == "capacity_remaining")
        return Result::value(gauge.capacityRemaining());
    if (call == "capacity_full")
        return Result::value(gauge.capacityFull());
    if (call == "capacity") {
        return Result::value(gauge.capacity(
            static_cast<Gauge::CapacityMeasureType>(number("capacity_measure_type"))));
    }
    if (call == "state_of_charge")
        return Result::value(gauge.stateOfCharge());
    if (call == "soc")
        return Result::value(
            gauge.soc(static_cast<Gauge::SocMeasureType>(number("soc_measure_type"))));
    if (call == "state_of_health")
        return Result::value(gauge.stateOfHealth());
    if (call == "soh")
        return Result::value(
            gauge.soh(static_cast<Gauge::SohMeasureType>(number("soh_measure_type"))));

    const auto source = static_cast<Gauge::TempMeasureType>(number("temp_measure_type"));
    if (call == "temperature")
        return Result::value(static_cast<double>(gauge.temperature(source)));
    if (call == "temperature_k")
        return Result::value(static_cast<double>(gauge.temperatureK(source)));
    if (call == "temperature_dk")
        return Result::value(gauge.temperatureDk(source));

    if (call == "flags")
        return Result::value(gauge.flags());
    if (call == "soc_flag")
        return Result::value(gauge.socFlag());
    if (call == "socf_flag")
        return Result::value(gauge.socfFlag());
    if (call == "sealed")
        return Result::value(gauge.sealed());
    if (call == "seal")
        return Result::value(gauge.seal());
    if (call == "unseal")
        return Result::value(gauge.unseal());

    if (call == "set_capacity")
        return Result::value(gauge.setCapacity(static_cast<uint16_t>(number("capacity"))));
    if (call == "set_soc1_thresholds")
        return Result::value(gauge.setSoc1Thresholds(number("set_soc"), number("clear_soc")));
    if (call == "soc1_set_threshold")
        return Result::value(gauge.soc1SetThreshold());
    if (call == "soc1_clear_threshold")
        return Result::value(gauge.soc1ClearThreshold());
    if (call == "set_socf_thresholds")
        return Result::value(gauge.setSocfThresholds(number("set_socf"), number("clear_socf")));
    if (call == "socf_set_threshold")
        return Result::value(gauge.socfSetThreshold());
    if (call == "socf_clear_threshold")
        return Result::value(gauge.socfClearThreshold());
    if (call == "set_soci_delta")
        return Result::value(gauge.setSociDelta(number("delta")));
    if (call == "soci_delta")
        return Result::value(gauge.sociDelta());

    if (call == "gpout_polarity")
        return Result::value(gauge.gpoutPolarity());
    if (call == "set_gpout_polarity")
        return Result::value(gauge.setGpoutPolarity(number("active_high") != 0));
    if (call == "gpout_function")
        return Result::value(gauge.gpoutFunction());
    if (call == "set_gpout_function")
        return Result::value(gauge.setGpoutFunction(number("gpout_function") != 0));
    if (call == "pulse_gpout")
        return Result::value(gauge.pulseGpout());

    if (call == "enter_config")
        return Result::value(gauge.enterConfig(number("user_control") != 0));
    if (call == "exit_config")
        return Result::value(gauge.exitConfig(number("resim", 1) != 0));
    if (call == "reset")
        return Result::value(gauge.reset());
    if (call == "soft_reset")
        return Result::value(gauge.softReset());

    if (call == "power_on") {
        gauge.powerOn();
    } else if (call == "power_off") {
        gauge.powerOff();
    } else {
        return Result::unknown();
    }
    return Result::success();
}
