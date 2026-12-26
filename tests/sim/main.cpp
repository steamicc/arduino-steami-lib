// SPDX-License-Identifier: GPL-3.0-or-later

// Proof that the library builds, links and runs for a target that is neither the board nor the
// native tests. Not a simulator: only the microphone hears something. The program ends with the
// number of failed checks.

#include <Arduino.h>
#include <STM32duinoBLE.h>
#include <STeaMi.h>
#include <SteamiPlatform.h>
#include <SteamiRadio.h>
#include <math.h>
#include <string.h>

#if defined(UNIT_TEST) || defined(ARDUINO_ARCH_STM32) || !defined(ARDUINO)
#error "the sim environment is a sketch build: ARDUINO, without UNIT_TEST nor STM32"
#endif
#if !defined(STEAMI_TARGET_SIM) || defined(STEAMI_TARGET_HOST) || defined(STEAMI_TARGET_STM32)
#error "the sim environment selects the sim target, and only that one"
#endif

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    Serial.print(ok ? "ok    " : "FAIL  ");
    Serial.println(what);
    failures += ok ? 0 : 1;
}

}  // namespace

int main() {
    Serial.begin(115200);

    uint8_t id[STEAMI_UNIQUE_ID_SIZE];
    steamiUniqueId(id);
    check(memcmp(id, "STeaMi-SIM-0", sizeof(id)) == 0, "the simulator gives the unique ID");

    const uint32_t cycles = steamiCycleCounter();
    delay(1);
    check(steamiCycleCounter() - cycles == 64000, "the simulator gives the cycle counter");

    SteamiIMP34DT05 microphone;
    check(microphone.begin(), "the microphone begins over the PDM source of the simulator");
    check(fabsf(microphone.dominantFrequencyHz() - 1000.0f) < 5.0f, "it hears the 1 kHz tone");
    microphone.end();

    check(Jacdac.deviceCount() == 0, "no Jacdac port: no module");

    SteamiRadio radio;
    check(radio.begin(), "the radio begins over STM32duinoBLE");
    check(strcmp(radio.name().c_str(), "STeaMi-654E") == 0, "its name comes from the unique ID");

    uint64_t publicKey[2] = {0, 0};
    uint64_t privateKey[2] = {0, 0};
    check(steamiRsaGenerateKeys(20, publicKey, privateKey), "RSA keys are drawn");

    return failures;
}
