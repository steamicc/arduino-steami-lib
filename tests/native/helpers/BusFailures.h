// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <unity.h>

#include <cstdint>
#include <vector>

#include "Wire.h"

// Runs `action` with a failure of its first request, then of its second one, and so on, and checks
// each time once the bus works again. `prepare` starts from a new bus.
template <typename Prepare, typename Action, typename Check>
void failEachRequest(Prepare prepare, Action action, Check check) {
    int failures = 0;
    for (bool failed = true; failed; failures += failed) {
        prepare();
        Wire.failRequestAfter(failures);
        action();
        failed = !Wire.requestFailurePending();
        Wire.failRequestAfter(-1);
        check();
    }
    TEST_ASSERT_GREATER_THAN(0, failures);
}

// The same, and each bit of the registers must keep its value or get the one that `action` gives
// without a failure: nothing else.
template <typename Prepare, typename Action>
void checkRegistersSurvive(uint8_t address, const std::vector<uint8_t>& regs, Prepare prepare,
                           Action action) {
    std::vector<uint8_t> before;
    std::vector<uint8_t> after;
    prepare();
    for (uint8_t reg : regs) {
        before.push_back(Wire.getRegister(address, reg));
    }
    action();
    for (uint8_t reg : regs) {
        after.push_back(Wire.getRegister(address, reg));
    }
    failEachRequest(prepare, action, [&] {
        for (size_t i = 0; i < regs.size(); i++) {
            const uint8_t value = Wire.getRegister(address, regs[i]);
            const uint8_t erased = (value ^ before[i]) & (value ^ after[i]);
            TEST_ASSERT_EQUAL_HEX8_MESSAGE(0, erased, "bits of another setting changed");
        }
    });
}
