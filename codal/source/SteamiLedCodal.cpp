// SPDX-License-Identifier: GPL-3.0-or-later

// The pins of SteamiLed on CODAL: the ones of steami.io.

#include <STeaMi.h>
#include <SteamiLed.h>

namespace {

// Bit c set: colour c lit. Kept here, for every SteamiLed object: getDigitalValue() would turn the
// pin into an input, and the LED off.
uint8_t gLit = 0;

codal::STM32Pin& pinOf(SteamiLed::Color c) {
    codal::STeaMiIO& io = codal::default_device_instance->io;
    return c == SteamiLed::RED ? io.ledRed : c == SteamiLed::GREEN ? io.ledGreen : io.ledBlue;
}

}  // namespace

// setDigitalValue() makes the pin an output.
void SteamiLed::beginPins() {}

void SteamiLed::writePin(Color c, bool lit) {
    const auto bit = static_cast<uint8_t>(1U << c);
    gLit = static_cast<uint8_t>(lit ? gLit | bit : gLit & ~bit);
    pinOf(c).setDigitalValue(lit ? 1 : 0);
}

bool SteamiLed::isLit(Color c) {
    return (gLit & (1U << c)) != 0;
}
