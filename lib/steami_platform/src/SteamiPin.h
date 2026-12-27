// SPDX-License-Identifier: GPL-3.0-or-later

// An output pin, for the driver cores. Given by each platform (SteamiPinArduino.cpp for Arduino).

#pragma once

#include <stdint.h>

#include "SteamiTarget.h"

#ifdef STEAMI_TARGET_CODAL
namespace codal {
class STM32Pin;
}
using SteamiPin = codal::STM32Pin*;
#else
using SteamiPin = uint8_t;
#endif

/// Drives the pin. On Arduino, the class of the sketches makes it an output first (pinMode());
/// CODAL does it at the first write.
void steamiPinWrite(SteamiPin pin, bool high);
