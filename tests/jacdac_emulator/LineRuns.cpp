// SPDX-License-Identifier: GPL-3.0-or-later
#include "LineRuns.h"

void RunExtractor::reset() {
    open_ = false;
    level_ = 0;
    ticks_ = 0;
}

void RunExtractor::feed(const uint8_t* samples, size_t n, std::vector<Run>& out) {
    feedEach(samples, n, [&out](const Run& run) { out.push_back(run); });
}
