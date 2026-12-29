// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The calls of tests/vectors/mcp23009e.json, on the C++ driver.

#include <SteamiMCP23009ECore.h>

#include <string>

#include "driver_vectors.h"

// watchChanges() takes a plain function: it finds the name of the callback here.
inline std::string mcp23009eWatchName;
inline void mcp23009eWatch(uint8_t gpx, uint8_t level) {
    driver_vectors::events.push_back(mcp23009eWatchName + " " + std::to_string(gpx) + " " +
                                     std::to_string(level));
}

// Expander is the class of the platform: the portable part has no begin().
template <class Expander>
driver_vectors::Result mcp23009eCall(Expander& expander, const driver_vectors::Step& step) {
    using driver_vectors::Result;
    const std::string call = step.call;
    const auto code = [&](const char* name) {
        return driver_vectors::hasArg(step, name)
                   ? static_cast<uint8_t>(driver_vectors::arg(step, name))
                   : uint8_t{0};
    };
    const char* callback = driver_vectors::argText(step, "callback");
    const std::string name = callback != nullptr ? callback : "";
    const auto edge = [name] { driver_vectors::events.push_back(name); };
    const auto change = [name](uint8_t level) {
        driver_vectors::events.push_back(name + " " + std::to_string(level));
    };

    if (call == "begin")
        return Result::ok(expander.begin());
    if (call == "setup") {
        return Result::ok(
            expander.setup(code("gpx"), code("direction"), code("pullup"), code("polarity")));
    }
    if (call == "interrupt_on_change")
        return Result::ok(expander.interruptOnChange(code("gpx"), change));
    if (call == "interrupt_on_falling")
        return Result::ok(expander.interruptOnFalling(code("gpx"), edge));
    if (call == "interrupt_on_rising")
        return Result::ok(expander.interruptOnRising(code("gpx"), edge));
    if (call == "interrupt_event")
        return Result::ok(expander.interruptEvent());
    if (call == "watched")
        return Result::value(expander.watched());
    if (call == "get_level")
        return Result::value(expander.getLevel(code("gpx")));
    if (call == "set_olat")
        return Result::ok(expander.setOlat(code("value")));
    if (call == "get_iodir")
        return Result::value(expander.getIodir());
    if (call == "get_ipol")
        return Result::value(expander.getIpol());
    if (call == "get_gpinten")
        return Result::value(expander.getGpinten());
    if (call == "get_defval")
        return Result::value(expander.getDefval());
    if (call == "get_intcon")
        return Result::value(expander.getIntcon());
    if (call == "get_gppu")
        return Result::value(expander.getGppu());
    if (call == "get_intf")
        return Result::value(expander.getIntf());
    if (call == "get_intcap")
        return Result::value(expander.getIntcap());
    if (call == "get_gpio")
        return Result::value(expander.getGpio());
    if (call == "get_olat")
        return Result::value(expander.getOlat());

    if (call == "set_iodir") {
        expander.setIodir(code("value"));
    } else if (call == "set_ipol") {
        expander.setIpol(code("value"));
    } else if (call == "set_gpinten") {
        expander.setGpinten(code("value"));
    } else if (call == "set_defval") {
        expander.setDefval(code("value"));
    } else if (call == "set_intcon") {
        expander.setIntcon(code("value"));
    } else if (call == "set_gppu") {
        expander.setGppu(code("value"));
    } else if (call == "set_gpio") {
        expander.setGpio(code("value"));
    } else if (call == "set_iocon") {
        expander.setIocon(MCP23009Config(code("config")));
    } else if (call == "set_level") {
        expander.setLevel(code("gpx"), code("level"));
    } else if (call == "disable_interrupt") {
        expander.disableInterrupt(code("gpx"));
    } else if (call == "watch_changes") {
        mcp23009eWatchName = name;
        expander.watchChanges(code("mask"), mcp23009eWatch);
    } else if (call == "reset") {
        expander.reset();
    } else if (call == "power_on") {
        expander.powerOn();
    } else if (call == "power_off") {
        expander.powerOff();
    } else {
        return Result::unknown();
    }
    return Result::success();
}
