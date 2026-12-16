// SPDX-License-Identifier: GPL-3.0-or-later
// Frames captured on the V1c bench (2026-12-15, sniff2.txt), shared by the Jacdac suites.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <vector>

// RGB Ring (Microsoft Research) and Light Sensor announces.
constexpr const char* JACDAC_BENCH_RING = "2bb90c00943aa9036cc36b98080000003f070200f0d40916";
constexpr const char* JACDAC_BENCH_LIGHT = "11990c00e031165675cb77ef080000001f0300001c9adc17";

inline std::vector<uint8_t> jacdacHex(const char* hex) {
    std::vector<uint8_t> out;
    auto nibble = [](char c) -> uint8_t { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
    for (size_t i = 0; hex[i] && hex[i + 1]; i += 2) {
        out.push_back(static_cast<uint8_t>(nibble(hex[i]) << 4 | nibble(hex[i + 1])));
    }
    return out;
}
