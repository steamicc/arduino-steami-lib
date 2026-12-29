# VL53L1X

Arduino/C++ driver for the ST `VL53L1X` Time-of-Flight distance sensor.

The driver provides a lightweight API for initializing the sensor,
starting ranging operations, and reading distance measurements over I2C.

## Hardware

* I2C Time-of-Flight distance sensor
* Default 7-bit I2C address: `0x29`
* Distance measurements returned in millimeters
* Based on the ST default configuration sequence
* STeaMi releases: V1a, V1b and V1c.

## Quick start

On the STeaMi board, the VL53L1X is routed to the **internal** I2C bus
(pins `I2C_INT_SDA` / `I2C_INT_SCL` from the variant, not the default
global `Wire`).
The board owns that bus: build the driver on `Steami.wire()`, which starts it on first use:

```cpp
#include <SteamiBoard.h>
#include <SteamiVL53L1X.h>

SteamiVL53L1X sensor(Steami.wire());  // the board's internal I2C bus

void setup() {
    Serial.begin(115200);

    if (!sensor.begin()) {
        Serial.println("VL53L1X not detected");
        while (true) delay(1000);
    }

    sensor.startRanging();
}

void loop() {
    if (sensor.dataReady()) {
        uint16_t distance = sensor.read();

        Serial.print("Distance: ");
        Serial.print(distance);
        Serial.println(" mm");
    }

    delay(50);
}
```

## Examples

| Example | What it does | Try it |
|---------|--------------|--------|
| [`BasicDistance`](examples/BasicDistance/) | Print the measured distance in millimetres to the Serial Monitor. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/vl53l1x#basicdistance) |
| [`ObjectCounter`](examples/ObjectCounter/) | Measure the background distance, then count each object passing in front of the sensor. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/vl53l1x#objectcounter) |
| [`GestureDetection`](examples/GestureDetection/) | Toggle the LED when a hand waves quickly in front of the sensor. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/vl53l1x#gesturedetection) |

Each example with a **Try it** link is explained, and can be flashed from the browser, on the [STeaMi wiki](https://wiki.steami.cc/docs/software/arduino/reference/exemples/vl53l1x).

### Building an example

```bash
make list-examples DRIVER=vl53l1x
make flash-vl53l1x/BasicDistance
```

This builds, uploads, and opens the serial monitor at 115200 baud. Swap
`flash-` for `capture-` to reliably capture the first lines printed at boot:

```bash
make capture-vl53l1x/BasicDistance DURATION=30
```

## API

All methods follow the collection conventions: `camelCase`, explicit
units where relevant, and minimal redundant prefixes.

### Lifecycle

| Method | Description |
|--------|-------------|
| `SteamiVL53L1X(TwoWire& wire = Wire, uint8_t address = VL53L1X_I2C_DEFAULT_ADDR)` | Construct a driver instance. |
| `bool begin()` | Reset the sensor, verify the device ID, and upload the default configuration. Returns `false` if the sensor is not detected. |
| `uint16_t deviceId()` | Read the device model ID register. |
| `void reset()` | Perform a software reset. |
| `void powerOff()` | Put the sensor into reset state. |
| `void powerOn()` | Release reset and power the device back on. |

### Ranging

| Method | Description |
|--------|-------------|
| `void startRanging()` | Start ranging measurements. |
| `void stopRanging()` | Stop ranging measurements. |
| `bool setContinuous(uint16_t budgetMs = 100, uint16_t periodMs = 0, DistanceMode mode = DistanceMode::LONG)` | Measure without stopping, one distance every `periodMs`; see [Continuous mode](#continuous-mode). Returns `false` when a transfer failed, or, changing nothing, for a wrong argument. |
| `bool setFast()` | Measure about 26 times per second, for a moving object; see [Fast distances](#fast-distances). Returns `false` when a transfer failed. |
| `bool dataReady()` | Check whether a new measurement is available. |
| `uint16_t distanceMm()` | Read the measured distance in millimeters; `0` when the measure is not valid (no target, weak signal…) or on a timeout. |
| `bool distanceMm(uint16_t& value)` | The same in `value`. Returns `false` when no measure came or a transfer failed; a measure that is not valid gives `true` and `0`. |
| `uint16_t read()` | Alias for `distanceMm()`. |
| `uint8_t rangeStatus() const` | Status of the last `distanceMm()`, numbered as in ST's driver: `0` valid, `1` sigma failed, `2` signal failed (no target or weak signal), `7` wrap-around, `255` unknown (no measure yet, or a timeout). |

### Fast distances

By default, every read that has to wait starts the measurement again: about 5 distances per
second. After `setFast()`, the sensor measures every 38 ms on its own, about 26 times per second,
up to about 1.3 m (short distance mode of ST's driver, 33 ms per measure). Each `distanceMm()`
waits for the next measurement, then returns it:

```cpp
sensor.begin();
sensor.setFast();
while (true) {
    Serial.println(sensor.distanceMm());
}
```

Doubtful measurements still give `0`, with their `rangeStatus()`. To do something else while
waiting, test `dataReady()` before `distanceMm()`. The sensor keeps a measurement until it is
read: after a pause in the program, the first distance can be an old one.

Call `setFast()` after `begin()`. It lasts until `begin()`, which goes back to the default
settings, or until `reset()` or `powerOff()`: call `begin()` after either one, because only
`begin()` loads the sensor configuration.

The settings are those of `set_continuous(33, mode="short")` in the MicroPython driver.

### Continuous mode

`setContinuous()` chooses the settings that `setFast()` fixes, with the arguments of
`set_continuous()` in the MicroPython driver:

* `budgetMs`: the time of one measure, 20, 33, 50, 100, 200 or 500 ms. Longer is steadier and sees
  farther. 15 ms exists in short mode only.
* `periodMs`: the time between two measures, from `budgetMs` to 1000; `0` gives `budgetMs + 5`.
* `mode`: `DistanceMode::LONG`, or `DistanceMode::SHORT`, up to about 1.3 m, which stands bright
  light better.

```cpp
sensor.begin();
sensor.setContinuous(200, 500);  // a steady distance, twice per second
```

It lasts as long as `setFast()`.

### Internal behavior

When `distanceMm()` is called by default and no data is available yet, the driver:

1. Starts ranging automatically
2. Polls the sensor until data becomes available
3. Reads the result block
4. Clears the interrupt flag
5. Returns the measured distance, or `0` when the range status is not valid

Only the raw status 9 of `RESULT__RANGE_STATUS` (`0x0089`, bits 4:0) is a valid measure; the
other codes are mapped like `VL53L1X_GetRangeStatus()` in ST's ULD driver.

The polling timeout is approximately 1 second. After `setContinuous()` or `setFast()`, step 1 is skipped, the timeout
is 2 seconds, and a sensor that no longer answers on I2C gives `0` at once.

### Default configuration

The driver uploads the ST recommended default configuration block during
`begin()` using the `DEFAULT_CONFIG` table embedded in the driver.

This includes:

* Interrupt configuration
* ROI configuration
* Sigma thresholds
* Intermeasurement periods
* VCSEL timing parameters

## Register constants

`SteamiVL53L1X_const.h` exports all public register definitions and bit masks,
including:

* Device identification registers
* Ranging control registers
* Interrupt status bits
* Result block offsets
* Default I2C address

Applications can directly access low-level registers if needed.

## Credits

The register values of `setContinuous()` come from ST's
[VL53L1X ULD driver](https://www.st.com/en/embedded-software/stsw-img009.html)
(Copyright (c) 2017, STMicroelectronics), used under its BSD 3-clause license, whose text is in
[`SteamiVL53L1XCore.cpp`](src/SteamiVL53L1XCore.cpp).

## Testing

Host-side unit tests under
[`tests/native/test_vl53l1x/`](../../tests/native/test_vl53l1x/) exercise the
driver against the `TwoWire` mock. Run them without hardware with:

```bash
make test-native/vl53l1x
```

On a connected board, `make test-hardware/vl53l1x` checks the real sensor.

## References

* Datasheet: [ST VL53L1X](https://www.st.com/resource/en/datasheet/vl53l1x.pdf).
* STeaMi wiki: [VL53L1X hardware page](https://wiki.steami.cc/docs/hardware/main-components/sensors/vl53l1x).
* MicroPython driver: [`vl53l1x`](https://github.com/steamicc/micropython-steami-lib/tree/main/lib/vl53l1x).

## License

GPL-3.0-or-later — see [LICENSE](../../LICENSE).
