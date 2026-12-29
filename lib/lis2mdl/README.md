# LIS2MDL

Arduino/C++ driver for the ST LIS2MDL 3-axis magnetometer on the STeaMi board.

## Hardware

* I2C sensor, default 7-bit address `0x1E`.
* Fixed ±50 gauss full scale, 1.5 mG/LSB (0.15 µT/LSB).
* Output Data Rate: 10, 20, 50, or 100 Hz.
* STeaMi releases: V1a, V1b and V1c.

## Quick start

On the STeaMi board, the LIS2MDL is routed to the **internal** I2C bus
(pins `I2C_INT_SDA` / `I2C_INT_SCL` from the variant, not the default
global `Wire`).
The board owns that bus: build the driver on `Steami.wire()`, which starts it on first use:

```cpp
#include <SteamiBoard.h>
#include <SteamiLIS2MDL.h>

SteamiLIS2MDL sensor(Steami.wire());  // the board's internal I2C bus

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {}

    if (!sensor.begin()) {
        Serial.println("LIS2MDL not detected");
        while (true) delay(1000);
    }

    sensor.setContinuous(10);
}

void loop() {
    if (sensor.dataReady()) {
        MagneticField f = sensor.magneticField();
        Serial.print(f.x); Serial.print(" ");
        Serial.print(f.y); Serial.print(" ");
        Serial.println(f.z);
    }
    delay(100);
}
```

See [examples/BasicReader/](examples/BasicReader/)
for the full sketch.

## Examples

| Example | What it does | Try it |
|---------|--------------|--------|
| [`BasicReader`](examples/BasicReader/) | Read X/Y/Z magnetic field, its strength \|B\| and temperature every 500 ms, then print the values to the Serial Monitor. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/lis2mdl#basicreader) |
| [`MagneticCalibration`](examples/MagneticCalibration/) | Interactive 2D hard-iron calibration: rotate the board flat, then display the offsets and the heading quality before and after with `calibrateQuality()`. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/lis2mdl#magneticcalibration) |
| [`MagnetCompass`](examples/MagnetCompass/) | Minimal console compass: a 3D calibration, then the heading and its direction label every 100 ms. | — |
| [`DoorSensor`](examples/DoorSensor/) | Detect a door opening and closing with a magnet: closed-door baseline, then a drop of 10 µT opens, a recovery under 6 µT closes. | — |
| [`FieldMap`](examples/FieldMap/) | Print X, Y, Z and \|B\| as a table every 500 ms, with the min/max range seen on each axis. | — |
| [`LowPowerOneShot`](examples/LowPowerOneShot/) | Keep the sensor idle between readings and take one `readOneShot()` measurement every 10 s. | — |
| [`TiltCompensatedHeading`](examples/TiltCompensatedHeading/) | Heading that stays right when the board is tilted, with the ISM330DL accelerometer; also prints the pitch and roll. | — |

The compass on the screen, the metal detector and the field logger live in the [`arduino-steami-sample`](https://github.com/steamicc/arduino-steami-sample/tree/main/examples/lis2mdl) sketches.

Each example with a **Try it** link is explained, and can be flashed from the browser, on the [STeaMi wiki](https://wiki.steami.cc/docs/software/arduino/reference/exemples/lis2mdl).

### Building an example

List available examples:

```bash
make list-examples
```

Then flash one:

```bash
make flash-lis2mdl/BasicReader
```

To capture the first lines printed at boot:

```bash
make capture-lis2mdl/BasicReader
make capture-lis2mdl/BasicReader DURATION=30
```

## API

All methods follow the collection conventions: `camelCase`, unit suffix
in method names when they carry ambiguity, no `read` / `get` prefix.

### Lifecycle

| Method | Description |
|--------|-------------|
| `SteamiLIS2MDL(TwoWire& wire = Wire, uint8_t address = LIS2MDL_I2C_ADDR, int odrHz = 10, bool tempComp = true, bool lowPower = false, bool drdyEnable = false)` | Construct. Defaults to global `Wire`, address `0x1E`, 10 Hz ODR, temperature compensation enabled. `odrHz` is 10, 20, 50, or 100. |
| `bool begin()` | Probe `WHO_AM_I`, configure the sensor, leave it in continuous mode. Returns `false`, before it writes any register, if the sensor is not detected or if `odrHz` is not a known rate. |
| `uint8_t deviceId()` | Reads `WHO_AM_I` (always `0x40`). |
| `void softReset(uint16_t waitMs = 10)` | Software reset via `SOFT_RST` bit in `CFG_REG_A`. |
| `void reboot(uint16_t waitMs = 10)` | Reload internal registers via `REBOOT` bit in `CFG_REG_A`. |
| `bool powerOn(const char* mode = "continuous")` | Exit idle mode. Pass `"continuous"` or `"single"`; any other mode writes nothing and returns `false`, as does a bus error. |
| `void powerOff()` | Switch to idle mode (low power). |
| `bool isIdle()` | Returns `true` if `MD1..0 == 0b11`. |
| `const char* getMode()` | Returns `"continuous"`, `"single"`, or `"idle"`. |
| `bool setMode(const char* mode)` | Write the `MD` bits of `CFG_REG_A`: `"continuous"`, `"single"` or `"idle"` (as in MicroPython and `getMode()`); `"powerdown"` is a synonym of `"idle"`. Any other mode writes nothing and returns `false`, as does a bus error. |

### Reading

If the sensor is idle when a read is requested, the driver automatically
triggers a one-shot conversion, polls `dataReady()` with a bounded timeout,
and returns the result. The caller does not have to manage modes manually.

The six output bytes are read in one I2C transaction (`begin()` sets BDU, so
the low and high bytes always belong to the same sample). A bus error or a
data-ready timeout is reported, as the MicroPython driver does with `OSError`:
`magneticField()` returns `{0, 0, 0}`, the versions which fill a variable
(`bool magneticField(MagneticField&)`, `bool readOneShot(MagneticField&)`,
`bool readTemperatureRaw(int16_t&)`) return `false`, the float readings (`magneticFieldUt()`, `calibratedField()`,
`magnitudeUt()`, `headingFlatOnly()`) return `NAN` and `directionLabel()`
returns `""`.

| Method | Return type | Description |
|--------|-------------|-------------|
| `magneticField()` | `MagneticField` (`Vec3i`) | Raw X/Y/Z in LSB (int16), `{0, 0, 0}` on failure. |
| `magneticField(MagneticField& value)` | `bool` | Same reading into `value`; `false` on a bus error or a data-ready timeout. |
| `magneticFieldRaw()` | `MagneticField` | Alias for `magneticField()`. |
| `magneticFieldUt()` | `MagneticFieldUt` (`Vec3f`) | Field in µT (0.15 µT/LSB), `NAN` on failure. |
| `calibratedField()` | `CalibratedField` (`Vec3f`) | Offset/scale corrected, unitless, `NAN` on failure. |
| `magnitudeUt()` | `float` | Total field strength in µT, `NAN` on failure. |
| `readAll()` | `ReadAll` | All channels in one call: `raw`, `ut`, `cal`, `tempC`, `status`. |
| `dataReady()` | `bool` | `true` when a fresh XYZ triplet is available (Zyxda bit). |
| `status()` | `uint8_t` | Raw `STATUS_REG` value. |
| `readIntSource()` | `uint8_t` | Raw `INT_SOURCE_REG` value. |

### Temperature

The LIS2MDL embeds a temperature sensor intended for internal magnetic
compensation. It has **no guaranteed absolute offset** (see datasheet
Table 4) — the driver applies an empirical 25 °C base offset confirmed
by Zephyr RTOS PR #35912. Use `setTemperatureOffset()` or `calibrateTemperature()`
to adjust against a reference thermometer. Each call replaces the previous
correction: `setTemperatureOffset()` resets the gain to 1.0.

| Method | Description |
|--------|-------------|
| `float temperature()` | Silicon temperature in °C (empirical, not ambient). `NAN` on a bus error or a data-ready timeout. |
| `int16_t readTemperatureRaw()` | Raw temperature LSB (8 LSB/°C). `0` on failure, which is also the value at 25 °C. |
| `bool readTemperatureRaw(int16_t& value)` | Same reading into `value`; `false` on a bus error or a data-ready timeout. |
| `void setTemperatureOffset(float offset)` | Additive offset in °C (resets gain to 1.0). |
| `void setTempOffset(float offset)` | Deprecated former name of `setTemperatureOffset()`, kept for the whole 1.x series and removed in 2.0.0. |
| `bool calibrateTemperature(float refLow, float measLow, float refHigh, float measHigh)` | Two-point linear correction. Returns `false` if `measLow == measHigh` and keeps the previous correction. |

### Modes

| Method | Description |
|--------|-------------|
| `bool setContinuous(int hz = 10)` | Continuous mode at the given ODR (10, 20, 50, or 100 Hz). Any other rate writes nothing, keeps the mode and returns `false`. |
| `void triggerOneShot()` | Non-blocking: start a single conversion. `dataReady()` is then `false` until the new measurement is there. |
| `MagneticField readOneShot()` | Trigger + wait + return. Returns `{0, 0, 0}` on timeout. |
| `bool readOneShot(MagneticField& value)` | Same measure into `value`; `false` on a bus error or a data-ready timeout. |
| `bool setOdr(int hz)` | Set ODR bits only (10, 20, 50, or 100 Hz), without changing mode. Any other rate writes nothing and returns `false`, as does a bus error. |

### Calibration

The min/max calibrations are all or nothing, as in the MicroPython driver
where a failed read raises `OSError` before any offset or scale changes: the
six values are only replaced when every sample was read.

| Method | Description |
|--------|-------------|
| `void setCalibrateStep(float xoff, float yoff, float zoff, float xscale, float yscale, float zscale)` | Set offsets and scales manually. |
| `bool calibrateMinmax2d(uint16_t samples = 300, uint16_t delayMs = 20)` | Min/max calibration on XY only — rotate board flat during acquisition. All or nothing: returns `false` and keeps the previous calibration when `samples` is 0 or a read fails (stops at the first failed read). |
| `bool calibrateMinmax3d(uint16_t samples = 600, uint16_t delayMs = 20)` | Min/max calibration on all 3 axes — rotate board in all directions. All or nothing: returns `false` and keeps the previous calibration when `samples` is 0 or a read fails (stops at the first failed read). |
| `CalibratedField calibrateApply(float x, float y, float z)` | Apply current offset/scale to a raw triplet. |
| `CalibrationQuality calibrateQuality(uint16_t samplesCheck = 200, uint16_t delayMs = 10)` | Evaluate calibration quality: center, radius dispersion, anisotropy. |
| `void calibrateReset()` | Reset offsets to 0 and scales to 1. |
| `MagCalibration readCalibration() const` | Current offsets and scales, `{xOff, yOff, zOff, xScale, yScale, zScale}` (same order as `setCalibrateStep()`). |
| `bool calibrateStep()` | Alias for `calibrateMinmax3d()`. |
| `char unturnedAxis(bool flat = false) const` | The first axis (`'X'`, `'Y'` or `'Z'`) the board was not turned enough on during the last calibration: its range (`2 x scale`) is under `MIN_CALIBRATION_RANGE_LSB` (200 LSB, about 30 uT, the threshold of `SteamiConfig::unturnedMagnetometerAxis()`) or is `NAN`. `'\0'` when every axis is plausible. `flat = true` checks X and Y only, after `calibrateMinmax2d()`. |
| `HwOffsets readHwOffsets()` | Read hardware offset registers (`OFFSET_*`). |
| `void setHwOffsets(int16_t x, int16_t y, int16_t z)` | Write hardware offset registers. |

### Heading / Compass

Heading: 0° when the top edge of the screen (the edge with the USB connector, which is on the back of the board) points north, increasing clockwise (`atan2(-x, y)`, measured on a V1c). Every heading is in [0, 360): 360 reads as 0.

Tilt-compensated heading: `headingWithTiltCompensation()` takes the ISM330DL acceleration in g on its own axes (screen up and flat: about `{0, 0, -1}`) and gives the same heading as `headingFlatOnly()` when the board is flat. It needs a 3D calibration (`calibrateMinmax3d()`): after `calibrateMinmax2d()`, `z` stays in raw LSB and the result is meaningless. It holds up to about 60° of tilt; `setHeadingFilter()` smooths the accelerometer noise.

```cpp
SteamiISM330DL::Vector3 a{};
if (imu.accelerationG(a)) {
    float heading = mag.headingWithTiltCompensation(Vec3f{a.x, a.y, a.z});
}
```

> **Note:** the sign of the LIS2MDL Z axis, `LIS2MDL_MAG_Z_SIGN` in `SteamiLIS2MDL_const.h`, is -1, measured on a V1c on 2026-11-28 ([micropython-steami-lib#344](https://github.com/steamicc/micropython-steami-lib/issues/344)): with a 15 s min/max calibration the heading stays within 6° in roll and 11° in pitch of the flat heading, where +1 errs by 40 to 55° in roll.

| Method | Description |
|--------|-------------|
| `float headingFlatOnly()` | Compass angle (0–360°) assuming the board is flat. Uses XY only. `NAN` on a failed read. |
| `float headingFromVectors(float x, float y, float z, bool calibrated = true)` | Angle from a raw or calibrated triplet. |
| `float headingFromVectorsTilt(float x, float y, float z, float ax, float ay, float az, bool calibrated = true)` | Tilt-compensated angle from a field triplet and an ISM330DL acceleration in g. `NAN` when the acceleration is zero or `NAN`. |
| `float headingWithTiltCompensation(const Vec3f& accel)` | Reads the field, then the tilt-compensated heading for `accel` (ISM330DL axes, in g). `NAN` on a failed read. |
| `float headingWithTiltCompensation(Vec3f (*readAccel)())` | Same, with an accelerometer callback. |
| `void setHeadingOffset(float deg)` | Software heading offset (physical 0° alignment). |
| `void setDeclination(float deg)` | Magnetic declination correction for true north. |
| `void setHeadingFilter(float alpha)` | Low-pass filter on heading via cos/sin averaging. `0` = off, `0.1–0.3` = light/medium. |
| `const char* directionLabel(float angle)` | Returns `"N"`, `"NE"`, `"E"`, … for an angle in degrees, negative or over 360 too. `""` for `NAN`. |
| `const char* directionLabel()` | Same for `headingFlatOnly()`: reads the sensor. `""` for a failed read. |

### Configuration

| Method | Description |
|--------|-------------|
| `void setLowPower(bool enabled)` | Toggle low-power mode (LP bit in `CFG_REG_A`). |
| `void setLowPass(bool enabled)` | Toggle low-pass filter (LPF bit in `CFG_REG_B`). |
| `void setOffsetCancellation(bool enabled, bool oneShot = false)` | Toggle hardware offset cancellation (`OFF_CANC`, bit 1 of `CFG_REG_B`); `oneShot` sets `OFF_CANC_ONE_SHOT` (bit 4) for single mode. |
| `void setBdu(bool enabled = true)` | Toggle block data update (BDU bit in `CFG_REG_C`). |
| `void setEndianness(bool bigEndian)` | Toggle byte order (BLE bit in `CFG_REG_C`). |
| `void useSpi4wire(bool enable)` | Toggle 4-wire SPI mode. |
| `void readRegisters(uint8_t startAddr, uint8_t length, uint8_t* buffer)` | Debug dump: read `length` consecutive registers into `buffer` (zero-filled first, so a short read leaves zeros). |

## Register constants

`SteamiLIS2MDL_const.h` exports register addresses (`LIS2MDL_*_REG`), the
expected `WHO_AM_I` value (`LIS2MDL_WHO_AM_I_VAL`), and temperature
conversion constants (`LIS2MDL_TEMP_SENSITIVITY`, `LIS2MDL_TEMP_OFFSET`)
so applications can access the part directly when needed.

## Testing

Host-side unit tests under [`tests/native/test_lis2mdl/`](../../tests/native/test_lis2mdl/)
exercise the driver against the `TwoWire` mock from
`tests/native/helpers/Wire.h`. Hardware validation tests under
[`tests/hardware/test_lis2mdl/`](../../tests/hardware/test_lis2mdl/)
run on a real STeaMi and verify device detection, field plausibility,
and sensor stability. Run them with:

```bash
make test-native/lis2mdl     # host only, no board required
make test-hardware/lis2mdl   # requires a connected STeaMi
```

## References

* Datasheet: [ST LIS2MDL](https://www.st.com/resource/en/datasheet/lis2mdl.pdf).
* STeaMi wiki: [LIS2MDL hardware page](https://wiki.steami.cc/docs/hardware/main-components/sensors/lis2mdl).
* MicroPython driver: [`lis2mdl`](https://github.com/steamicc/micropython-steami-lib/tree/main/lib/lis2mdl).

## License

GPL-3.0-or-later — see [LICENSE](../../LICENSE).
