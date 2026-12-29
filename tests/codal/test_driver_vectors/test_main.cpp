// SPDX-License-Identifier: GPL-3.0-or-later

// The cases shared with micropython-steami-lib, on the CODAL classes: see tests/TESTING.md.

#include <SteamiBME280.h>
#include <SteamiBQ27441.h>
#include <SteamiISM330DL.h>
#include <SteamiLIS2MDL.h>
#include <SteamiWsenHids.h>
#include <unity.h>

#include "bme280_calls.h"
#include "bme280_vectors.h"
#include "bq27441_calls.h"
#include "bq27441_vectors.h"
#include "driver_vectors_unity.h"
#include "ism330dl_calls.h"
#include "ism330dl_vectors.h"
#include "lis2mdl_calls.h"
#include "lis2mdl_vectors.h"
#include "wsen_hids_calls.h"
#include "wsen_hids_vectors.h"

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    driver_vectors::runAll<SteamiBME280, codal::STM32I2C>(bme280_vectors::DRIVER, bme280Call);
    driver_vectors::runAll<SteamiBQ27441, codal::STM32I2C>(bq27441_vectors::DRIVER, bq27441Call);
    driver_vectors::runAll<SteamiISM330DL, codal::STM32I2C>(ism330dl_vectors::DRIVER, ism330dlCall);
    driver_vectors::runAll<SteamiLIS2MDL, codal::STM32I2C>(lis2mdl_vectors::DRIVER, lis2mdlCall);
    driver_vectors::runAll<SteamiWsenHids, codal::STM32I2C>(wsen_hids_vectors::DRIVER,
                                                            wsenHidsCall);
    return UNITY_END();
}
