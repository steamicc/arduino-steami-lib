# STeaMi Platform

What the drivers need from the chip and the Arduino API does not give. Internal to the library:
sketches do not use it, and `STeaMi.h` does not list it.

| Function | On the board | Elsewhere, by default |
|----------|--------------|-----------------------|
| `steamiUniqueId()` | unique ID of the STM32 (12 bytes) | zeros |
| `steamiCycleCounter()`, `steamiEnableCycleCounter()` | DWT cycle counter, inline | 0 |
| `steamiEntropy()` | `micros()` | 0 |
| `SteamiInterruptGuard` | masks the interrupts, inline | nothing |

## Driver cores

The portable part of a driver (`Steami<Chip>Core`) includes these headers and nothing of Arduino:

| Header | Content |
|--------|---------|
| `SteamiI2cDevice.h` | one chip on an I2C bus: `i2cSend()`, `i2cReceive()`, `i2cWrite()`, `i2cRead()` |
| `SteamiTime.h` | `steamiMillis()`, `steamiSleepMs()` |
| `SteamiString.h` | `SteamiString`: `String` on Arduino, `std::string` under CODAL |
| `SteamiInterrupt.h` | `SteamiInterruptGuard` and the cycle counter, for a driver that works in an interrupt |
| `SteamiPin.h` | `SteamiPin`, an output pin, and `steamiPinWrite()` |

## Targets

`SteamiTarget.h` defines exactly one of these macros:

| Macro | When |
|-------|------|
| `STEAMI_TARGET_SIM` | the build defines `STEAMI_SIM` |
| `STEAMI_TARGET_STM32` | the STM32 Arduino core, also when a test runs on the board |
| `STEAMI_TARGET_CODAL` | the build defines `STEAMI_CODAL` |
| `STEAMI_TARGET_HOST` | the native tests (`UNIT_TEST`) |

The Arduino IDE compiles every file of `src/`, so each implementation starts with its own guard.
It also defines `STEAMI_ON_BOARD` for the code that runs on the chip, under Arduino or CODAL: the
tests of `codal/` on the computer are the CODAL target without it.

A guard tests one of these names, never `UNIT_TEST` or `ARDUINO_ARCH_STM32`:
`scripts/tests/test_target_guard_rules.py` checks it.

Outside the board the functions are weak: a test or a simulator defines a function of the same
name, and the linker takes that one.

## Testing

```bash
make test-native/steami_platform
make test-native/i2c_device
make test-hardware/steami_platform   # any STeaMi
```

## License

GPL-3.0-or-later — see [LICENSE](../../LICENSE).
