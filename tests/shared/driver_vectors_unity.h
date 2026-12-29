// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// One Unity test per shared case, on the fake bus of the suite (TwoWire or codal::STM32I2C).

#include <unity.h>

#include "driver_vectors.h"

namespace driver_vectors {

// Unity leaves a failed or ignored test with a longjmp: no string may be created in reportCase().
inline std::string currentMessage;
inline bool currentPassed = false;
inline bool currentDiffers = false;

inline void reportCase() {
    if (!currentDiffers) {
        TEST_ASSERT_TRUE_MESSAGE(currentPassed, currentMessage.c_str());
        return;
    }
    TEST_ASSERT_FALSE_MESSAGE(currentPassed,
                              "no difference any more: remove \"differs\" from the case");
    TEST_IGNORE_MESSAGE(currentMessage.c_str());
}

// `call` is Result(Sensor&, const Step&).
template <class Sensor, class Bus, class Call>
void runAll(const Driver& driver, Call call) {
    for (const Case& c : driver.cases) {
        Bus bus;
        RegisterChip chip(driver.autoIncrementBit);
        bus.attachDevice(driver.address, &chip);
        Sensor sensor(bus);
        currentMessage = run(driver, c, chip, [&](const Step& s) { return call(sensor, s); });
        currentPassed = currentMessage.empty();
        currentDiffers = c.differs != nullptr;
        if (currentDiffers) {
            currentMessage = currentMessage + ", see " + c.differs;
        }
        UnityDefaultTestRun(reportCase, c.name, __LINE__);
    }
}

}  // namespace driver_vectors
