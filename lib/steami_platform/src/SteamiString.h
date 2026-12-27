// SPDX-License-Identifier: GPL-3.0-or-later

// The type of the texts that the library gives: String on Arduino, std::string under CODAL.

#pragma once

#include "SteamiTarget.h"

#ifdef STEAMI_TARGET_CODAL
#include <string>
using SteamiString = std::string;
#else
#include <WString.h>
using SteamiString = String;
#endif
