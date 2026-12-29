// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The calls of tests/vectors/apds9960.json, on the C++ driver.

#include <SteamiAPDS9960Core.h>

#include <string>

#include "driver_vectors.h"

inline driver_vectors::Result apds9960Call(SteamiAPDS9960Core& sensor,
                                           const driver_vectors::Step& step) {
    using driver_vectors::Result;
    using Core = SteamiAPDS9960Core;
    const std::string call = step.call;
    const auto number = [&](const char* name) {
        return static_cast<uint16_t>(driver_vectors::arg(step, name));
    };
    const auto code = [&](const char* name) { return static_cast<uint8_t>(number(name)); };
    const auto flag = [&](const char* name) { return driver_vectors::arg(step, name) == 1.0; };
    const auto reading = [](bool done, uint16_t value) {
        return done ? Result::value(value) : Result::ok(false);
    };
    const auto choice = [](auto value) { return Result::value(static_cast<uint8_t>(value)); };
    const bool byDefault = !driver_vectors::hasArg(step, "interrupts");

    uint16_t light = 0;
    if (call == "begin")
        return Result::ok(sensor.begin());
    if (call == "device_id")
        return Result::value(sensor.deviceId());
    if (call == "ambient_light") {
        const bool done = sensor.ambientLight(light);
        return reading(done, light);
    }
    if (call == "red_light") {
        const bool done = sensor.redLight(light);
        return reading(done, light);
    }
    if (call == "green_light") {
        const bool done = sensor.greenLight(light);
        return reading(done, light);
    }
    if (call == "blue_light") {
        const bool done = sensor.blueLight(light);
        return reading(done, light);
    }
    if (call == "proximity") {
        uint8_t level = 0;
        const bool done = sensor.proximity(level);
        return reading(done, level);
    }
    if (call == "set_mode")
        return Result::ok(sensor.setMode(static_cast<Core::Mode>(code("mode")), flag("enable")));
    if (call == "get_mode")
        return Result::value(sensor.mode());
    if (call == "data_ready")
        return Result::value(sensor.dataReady());
    if (call == "light_ready")
        return Result::value(sensor.lightReady());
    if (call == "proximity_ready")
        return Result::value(sensor.proximityReady());
    if (call == "is_gesture_available")
        return Result::value(sensor.gestureAvailable());
    if (call == "get_prox_gain_comp_enable")
        return Result::value(sensor.proximityGainCompensationEnabled());
    if (call == "get_prox_photo_mask")
        return Result::value(sensor.proximityPhotodiodeMask());
    if (call == "get_gesture_enter_thresh")
        return Result::value(sensor.gestureEnterThreshold());
    if (call == "get_gesture_exit_thresh")
        return Result::value(sensor.gestureExitThreshold());
    if (call == "get_light_int_low_threshold")
        return Result::value(sensor.lightInterruptLowThreshold());
    if (call == "get_light_int_high_threshold")
        return Result::value(sensor.lightInterruptHighThreshold());
    if (call == "get_proximity_int_low_threshold")
        return Result::value(sensor.proximityInterruptLowThreshold());
    if (call == "get_proximity_int_high_threshold")
        return Result::value(sensor.proximityInterruptHighThreshold());
    if (call == "get_ambient_light_int_enable")
        return Result::value(sensor.ambientLightInterruptEnabled());
    if (call == "get_proximity_int_enable")
        return Result::value(sensor.proximityInterruptEnabled());
    if (call == "get_gesture_int_enable")
        return Result::value(sensor.gestureInterruptEnabled());
    if (call == "get_gesture_mode")
        return Result::value(sensor.gestureModeEnabled());
    if (call == "gesture")
        return choice(sensor.readGesture());
    if (call == "get_led_drive")
        return choice(sensor.ledDrive());
    if (call == "get_proximity_gain")
        return choice(sensor.proximityGain());
    if (call == "get_ambient_light_gain")
        return choice(sensor.ambientLightGain());
    if (call == "get_led_boost")
        return choice(sensor.ledBoost());
    if (call == "get_gesture_gain")
        return choice(sensor.gestureGain());
    if (call == "get_gesture_led_drive")
        return choice(sensor.gestureLedDrive());
    if (call == "get_gesture_wait_time")
        return choice(sensor.gestureWaitTime());

    if (call == "enable_light_sensor") {
        byDefault ? sensor.enableLightSensor() : sensor.enableLightSensor(flag("interrupts"));
    } else if (call == "disable_light_sensor") {
        sensor.disableLightSensor();
    } else if (call == "enable_proximity_sensor") {
        byDefault ? sensor.enableProximitySensor()
                  : sensor.enableProximitySensor(flag("interrupts"));
    } else if (call == "disable_proximity_sensor") {
        sensor.disableProximitySensor();
    } else if (call == "enable_gesture_sensor") {
        byDefault ? sensor.enableGestureSensor() : sensor.enableGestureSensor(flag("interrupts"));
    } else if (call == "disable_gesture_sensor") {
        sensor.disableGestureSensor();
    } else if (call == "set_led_drive") {
        sensor.setLedDrive(static_cast<Core::LedDrive>(code("drive")));
    } else if (call == "set_proximity_gain") {
        sensor.setProximityGain(static_cast<Core::ProximityGain>(code("gain")));
    } else if (call == "set_ambient_light_gain") {
        sensor.setAmbientLightGain(static_cast<Core::AmbientLightGain>(code("drive")));
    } else if (call == "set_led_boost") {
        sensor.setLedBoost(static_cast<Core::LedBoost>(code("boost")));
    } else if (call == "set_gesture_gain") {
        sensor.setGestureGain(static_cast<Core::GestureGain>(code("gain")));
    } else if (call == "set_gesture_led_drive") {
        sensor.setGestureLedDrive(static_cast<Core::LedDrive>(code("drive")));
    } else if (call == "set_gesture_wait_time") {
        sensor.setGestureWaitTime(static_cast<Core::GestureWaitTime>(code("time")));
    } else if (call == "set_prox_gain_comp_enable") {
        sensor.setProximityGainCompensation(flag("enable"));
    } else if (call == "set_ambient_light_int_enable") {
        sensor.setAmbientLightInterrupt(flag("enable"));
    } else if (call == "set_proximity_int_enable") {
        sensor.setProximityInterrupt(flag("enable"));
    } else if (call == "set_gesture_int_enable") {
        sensor.setGestureInterrupt(flag("enable"));
    } else if (call == "set_gesture_mode") {
        sensor.setGestureMode(flag("enable"));
    } else if (call == "set_prox_photo_mask") {
        sensor.setProximityPhotodiodeMask(code("mask"));
    } else if (call == "set_gesture_enter_thresh") {
        sensor.setGestureEnterThreshold(code("threshold"));
    } else if (call == "set_gesture_exit_thresh") {
        sensor.setGestureExitThreshold(code("threshold"));
    } else if (call == "set_light_int_low_threshold") {
        sensor.setLightInterruptLowThreshold(number("threshold"));
    } else if (call == "set_light_int_high_threshold") {
        sensor.setLightInterruptHighThreshold(number("threshold"));
    } else if (call == "set_proximity_int_low_threshold") {
        sensor.setProximityInterruptLowThreshold(code("threshold"));
    } else if (call == "set_proximity_int_high_threshold") {
        sensor.setProximityInterruptHighThreshold(code("threshold"));
    } else if (call == "clear_ambient_light_int") {
        sensor.clearAmbientLightInterrupt();
    } else if (call == "clear_proximity_int") {
        sensor.clearProximityInterrupt();
    } else if (call == "power_on") {
        sensor.powerOn();
    } else if (call == "power_off") {
        sensor.powerOff();
    } else {
        return Result::unknown();
    }
    return Result::success();
}
