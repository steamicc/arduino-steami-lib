// SPDX-License-Identifier: GPL-3.0-or-later

// The cases shared with micropython-steami-lib, on the CODAL classes: see tests/TESTING.md.

#include <SteamiAPDS9960.h>
#include <SteamiBME280.h>
#include <SteamiBQ27441.h>
#include <SteamiISM330DL.h>
#include <SteamiLIS2MDL.h>
#include <SteamiMCP23009E.h>
#include <SteamiVL53L1X.h>
#include <SteamiWsenHids.h>
#include <SteamiWsenPads.h>
#include <unity.h>

#include "apds9960_calls.h"
#include "apds9960_vectors.h"
#include "bme280_calls.h"
#include "bme280_vectors.h"
#include "bq27441_calls.h"
#include "bq27441_vectors.h"
#include "driver_vectors_unity.h"
#include "ism330dl_calls.h"
#include "ism330dl_vectors.h"
#include "lis2mdl_calls.h"
#include "lis2mdl_vectors.h"
#include "mcp23009e_calls.h"
#include "mcp23009e_vectors.h"
#include "vl53l1x_calls.h"
#include "vl53l1x_vectors.h"
#include "wsen_hids_calls.h"
#include "wsen_hids_vectors.h"
#include "wsen_pads_calls.h"
#include "wsen_pads_vectors.h"

static codal::STM32Pin resetPin;

// With its reset pin, the expander takes only a bus, as the other drivers.
class Expander : public SteamiMCP23009E {
   public:
    explicit Expander(codal::STM32I2C& i2c) : SteamiMCP23009E(i2c, resetPin) {}
};

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    driver_vectors::runAll<SteamiAPDS9960, codal::STM32I2C>(apds9960_vectors::DRIVER, apds9960Call);
    driver_vectors::runAll<SteamiBME280, codal::STM32I2C>(bme280_vectors::DRIVER, bme280Call);
    driver_vectors::runAll<SteamiBQ27441, codal::STM32I2C>(bq27441_vectors::DRIVER, bq27441Call);
    driver_vectors::runAll<SteamiISM330DL, codal::STM32I2C>(ism330dl_vectors::DRIVER, ism330dlCall);
    driver_vectors::runAll<SteamiLIS2MDL, codal::STM32I2C>(lis2mdl_vectors::DRIVER, lis2mdlCall);
    driver_vectors::runAll<Expander, codal::STM32I2C>(mcp23009e_vectors::DRIVER,
                                                      mcp23009eCall<Expander>);
    driver_vectors::runAll<SteamiVL53L1X, codal::STM32I2C>(vl53l1x_vectors::DRIVER, vl53l1xCall);
    driver_vectors::runAll<SteamiWsenHids, codal::STM32I2C>(wsen_hids_vectors::DRIVER,
                                                            wsenHidsCall);
    driver_vectors::runAll<SteamiWsenPads, codal::STM32I2C>(wsen_pads_vectors::DRIVER,
                                                            wsenPadsCall);
    return UNITY_END();
}
