# WSEN-PADS

Arduino/C++ driver for the Würth Elektronik WSEN-PADS barometric pressure
and temperature sensor on the STeaMi board.

## Hardware

* I2C sensor, default 7-bit address `0x5D` (SAO pin tied high). The alternate
  `0x5C` address is exposed as `WSEN_PADS_I2C_ADDR_SAO_LOW`.
* No factory calibration block — conversions use the fixed sensitivity
  constants from the datasheet (1 LSB = 1/4096 hPa for pressure, 0.01 °C for
  temperature).
* STeaMi releases: V1a and V1b (the V1c has a BME280 instead).

## Quick start

On the STeaMi board, the WSEN-PADS is routed to the **internal** I2C bus
(pins `I2C_INT_SDA` / `I2C_INT_SCL` from the variant, not the default global
`Wire`).
The board owns that bus: build the driver on `Steami.wire()`, which starts it on first use:

```cpp
#include <SteamiBoard.h>
#include <SteamiWsenPads.h>

SteamiWsenPads sensor(Steami.wire());  // the board's internal I2C bus

void setup() {
    Serial.begin(115200);

    if (!sensor.begin()) {
        Serial.println("WSEN-PADS not detected");
        while (true) delay(1000);
    }

    sensor.setContinuous(ODR_1_HZ);
}

void loop() {
    auto r = sensor.read();
    Serial.print(r.pressure);
    Serial.print(" hPa / ");
    Serial.print(r.temperature);
    Serial.println(" C");
    delay(1000);
}
```

## Examples

| Example | What it does | Try it |
|---------|--------------|--------|
| [`read_pressure_temperature`](examples/read_pressure_temperature/) | Baseline sketch: print pressure (hPa) and temperature (°C) every second. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/wsen-pads#read_pressure_temperature) |
| [`altitude`](examples/altitude/) | Estimate altitude from pressure using the international standard atmosphere model. Tunable sea-level reference for local QNH calibration. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/wsen-pads#altitude) |
| [`floor_detector`](examples/floor_detector/) | Calibrate a reference altitude over 10 samples, then report floor changes as the carrier moves. Hysteresis margin avoids oscillating on a boundary. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/wsen-pads#floor_detector) |
| [`continuous_reader`](examples/continuous_reader/) | Continuous mode at 10 Hz: print 10 pressure and temperature readings, every 0.5 s. | — |
| [`one_shot_reader`](examples/one_shot_reader/) | One-shot mode: 10 single conversions with `readOneShot()`, every 0.5 s. | — |
| [`altitude_calibration`](examples/altitude_calibration/) | Deduce the sea-level pressure from a known altitude, then print the calibrated altitude every second. | — |
| [`pressure_trend`](examples/pressure_trend/) | Read the pressure every 10 s, keep the last 10 values and print whether it is rising, falling or stable. | — |
| [`temp_pressure_display`](examples/temp_pressure_display/) | Print temperature and pressure with `#` bar graphs, rewritten in place every second. | — |
| [`threshold_alert`](examples/threshold_alert/) | Print an alert when the pressure drops below 1000 hPa, and a notice when it comes back above. | — |

The weather station lives in the [`arduino-steami-sample`](https://github.com/steamicc/arduino-steami-sample/tree/main/examples/wsen-pads) sketches.

Each example is explained, and can be flashed from the browser, on the [STeaMi wiki](https://wiki.steami.cc/docs/software/arduino/reference/exemples/wsen-pads).

### Building an example

```bash
make list-examples DRIVER=wsen-pads
make flash-wsen-pads/altitude
```

This builds, uploads, and opens the serial monitor at 115200 baud. Swap
`flash-` for `capture-` to reliably capture the first lines printed at boot:

```bash
make capture-wsen-pads/altitude DURATION=30
```

## API

All methods follow the library conventions: `camelCase`, units in method
names only when ambiguous, no `read` / `get` prefix, `read()` for the
combined struct reading.

### Lifecycle

| Method | Description |
|--------|-------------|
| `SteamiWsenPads(TwoWire& wire = Wire, uint8_t address = WSEN_PADS_I2C_DEFAULT_ADDR)` | Construct. Defaults to the global `Wire` and address `0x5D`. |
| `bool begin()` | Wait for boot, probe `DEVICE_ID`, apply default config (BDU + auto-increment, ODR=power-down). Returns `false` if the sensor is not detected. |
| `uint8_t deviceId()` | Reads `DEVICE_ID` (always `0xB3`). |
| `void softReset()` / `bool reboot()` | Software reset or memory reboot via `CTRL2.SWRESET` / `CTRL2.BOOT`. Both re-apply the default config afterwards. `reboot()` returns `false` when the chip does not start again. |
| `bool powerOn(uint8_t odr = ODR_1_HZ)` / `void powerOff()` | Start or stop continuous measurement. `powerOn()` is `setContinuous(odr)`. |

### Reading

If the part is in power-down when a read is requested, the driver auto-
triggers a one-shot, polls `dataReady()` with a timeout, and returns the
result. The caller doesn't have to manage modes manually. On timeout the
read returns `NaN` so silent stale readings can't propagate; callers can
check with `isnan()`.

| Method | Description |
|--------|-------------|
| `float pressureHpa()` | Pressure in hPa. |
| `float pressurePa()` / `float pressureKpa()` | Same reading in Pa / kPa. |
| `float temperature()` | Temperature in °C, with the user calibration (gain and offset) applied. |
| `ReadResult read()` | Both channels — `{pressure, temperature}`. |
| `bool dataReady()` | Both `P_DA` and `T_DA` set in `STATUS`. |
| `bool pressureReady()` / `bool temperatureReady()` | Per-channel readiness. |

### Modes

| Method | Description |
|--------|-------------|
| `bool setContinuous(uint8_t odr = ODR_1_HZ, bool lowNoise = false, bool lowPass = false, bool lowPassStrong = false)` | Continuous mode. Pass one of the `ODR_*` constants (1 / 10 / 25 / 50 / 75 / 100 / 200 Hz). The low-noise mode and the low-pass filter are switched off unless asked. Returns `false` and changes nothing for an unknown rate, or for the low-noise mode at 100 / 200 Hz. |
| `void triggerOneShot(bool lowNoise = false)` | Non-blocking: power-down + arm `CTRL2.ONE_SHOT`. A sample left unread before the call is dropped. Pair with `dataReady()` polling, or just call `readOneShot()`. |
| `ReadResult readOneShot(bool lowNoise = false)` | Trigger + wait for `dataReady` + read + return. Returns `{NaN, NaN}` on timeout. |

### Calibration

The user correction is `gain * factory + offset`, applied after the factory
conversion. Each call replaces the previous correction, as in the other
temperature drivers and in MicroPython: `setTemperatureOffset()` sets the
gain back to 1.

| Method | Description |
|--------|-------------|
| `void setTemperatureOffset(float offset)` | °C offset (resets the gain to 1). |
| `bool calibrateTemperature(float refLow, float measLow, float refHigh, float measHigh)` | Two-point user calibration, from readings taken without calibration. Returns `false` if `measLow == measHigh` and keeps the previous correction. |

### Driver-specific tuning

| Method | Description |
|--------|-------------|
| `void enableLowPass(bool strong = false)` | Enable the LPF2 pressure filter. `strong = true` selects ODR/20 bandwidth, otherwise ODR/9. |
| `void disableLowPass()` | Disable the LPF2 pressure filter. |
| `bool enableLowNoise()` / `bool disableLowNoise()` | Toggle `CTRL2.LOW_NOISE_EN` at the current rate: call them after `setContinuous()`. The measures stop for the time of the change, as the datasheet asks. `enableLowNoise()` returns `false` at 100 Hz / 200 Hz, where the mode is not allowed. |

## Register constants

`SteamiWsenPads_const.h` exports register addresses (`REG_*`), bit masks
(`CTRL1_*`, `CTRL2_*`, `STATUS_*`, `INT_SOURCE_*`), ODR values (`ODR_*`),
and conversion constants (`PRESSURE_HPA_PER_DIGIT`,
`TEMPERATURE_C_PER_DIGIT`, etc.) so applications can poke the part
directly if they need something outside the driver's API surface.

## Testing

Host-side unit tests under
[`tests/native/test_wsen_pads/`](../../tests/native/test_wsen_pads/) exercise
the driver against the `TwoWire` mock and the shared
[`driver_checks.h`](../../tests/shared/driver_checks.h) helpers. Run them
without hardware with:

```bash
make test-native/wsen_pads
```

The hardware suite under
[`tests/hardware/test_wsen_pads/`](../../tests/hardware/test_wsen_pads/)
checks the real sensor: `begin()`, `deviceId()`, plausible pressure and
temperature, and a power cycle. The integration suite under
[`tests/integration/test_wsen_pads/`](../../tests/integration/test_wsen_pads/)
checks repeated measurements. Both need a STeaMi V1a or V1b (the V1c has a
BME280 instead, and the suites are ignored there):

```bash
make test-hardware/wsen_pads
make test-integration/wsen_pads
```

## References

* Product page and datasheet: [Würth Elektronik WSEN-PADS 2511020213301](https://www.we-online.com/en/components/products/WSEN-PADS_1).
* STeaMi wiki: [WSEN-PADS hardware page](https://wiki.steami.cc/docs/hardware/main-components/sensors/wsen-pads).
* MicroPython driver: [`wsen-pads`](https://github.com/steamicc/micropython-steami-lib/tree/main/lib/wsen-pads).

## License

GPL-3.0-or-later — see [LICENSE](../../LICENSE).
