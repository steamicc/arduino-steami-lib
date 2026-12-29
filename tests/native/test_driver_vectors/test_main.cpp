// SPDX-License-Identifier: GPL-3.0-or-later

// The cases shared with micropython-steami-lib, on the Arduino classes: see tests/TESTING.md.

#include <SteamiWsenHids.h>
#include <unity.h>

#include "Wire.h"
#include "driver_vectors_unity.h"
#include "wsen_hids_calls.h"
#include "wsen_hids_vectors.h"

void setUp(void) {}
void tearDown(void) {}

int main() {
    UNITY_BEGIN();
    driver_vectors::runAll<SteamiWsenHids, TwoWire>(wsen_hids_vectors::DRIVER, wsenHidsCall);
    return UNITY_END();
}
