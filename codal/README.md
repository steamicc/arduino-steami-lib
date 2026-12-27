# STeaMi drivers for CODAL

The same drivers as on Arduino, for the programs written with [CODAL](https://github.com/letssteam/codal). A driver has three parts:

| Part | Where | Content |
|------|-------|---------|
| Core | `lib/<driver>/src/Steami<Chip>Core.{h,cpp}` | registers, computation, state |
| Arduino class | `lib/<driver>/src/Steami<Chip>.h` | what a sketch uses |
| CODAL class | `codal/inc/Steami<Chip>.h` | what a CODAL program uses: the same methods, plus events |

Drivers ready for CODAL: `SteamiBME280`, `SteamiWsenHids`, `SteamiWsenPads`, `SteamiISM330DL`, `SteamiLIS2MDL`, `SteamiAPDS9960`,
`SteamiVL53L1X`, `SteamiBQ27441`, `SteamiMCP23009E`, `SteamiDaplinkBridge`, `SteamiDaplinkFlash`, `SteamiConfig`, `SteamiIMP34DT05`, `SteamiGC9A01`, `SteamiSSD1327`.

## Use it in a program

Add the library to `codal.json`, with the tag of a release:

```json
"libraries": [
  {
    "name": "arduino-steami-lib",
    "url": "https://github.com/steamicc/arduino-steami-lib",
    "branch": "vX.Y.Z",
    "type": "git"
  }
]
```

```cpp
#include <STeaMi.h>
#include <SteamiBME280.h>

codal::STeaMi steami;
SteamiBME280 sensor(steami.i2cInt);

int main() {
    steami.init();
    if (sensor.begin()) {
        float celsius = sensor.temperature();
    }
}
```

## Events

`startEvents(periodMs)` measures by itself, then sends the event `STEAMI_EVT_DATA_UPDATE` from the quantities of the sensor. A listener reads the values with `last()`.

| Class | Board | Sources |
|-------|-------|---------|
| `SteamiBME280` | V1c | `DEVICE_ID_THERMOMETER`, `DEVICE_ID_HUMIDITY`, `DEVICE_ID_PRESSURE` |
| `SteamiWsenHids` | V1a, V1b | `DEVICE_ID_THERMOMETER`, `DEVICE_ID_HUMIDITY` |
| `SteamiWsenPads` | V1a, V1b | `DEVICE_ID_PRESSURE` |
| `SteamiISM330DL` | all | `DEVICE_ID_ACCELEROMETER`, `DEVICE_ID_GYROSCOPE` |
| `SteamiLIS2MDL` | all | `DEVICE_ID_COMPASS` |
| `SteamiAPDS9960` | V1a, V1b | what is enabled: `DEVICE_ID_LIGHT_SENSOR`, `STEAMI_ID_PROXIMITY`, `STEAMI_ID_HAND_GESTURE` (its value is the gesture) |
| `SteamiVL53L1X` | all | `DEVICE_ID_DISTANCE` |
| `SteamiIMP34DT05` | all | `DEVICE_ID_SYSTEM_MICROPHONE` (the sound level) |

So each quantity has one source, whatever the board. The WSEN-PADS measures a temperature too: `last()` gives it, without an event.

`SteamiBQ27441` has no event: a program reads the battery when it needs it. `SteamiMCP23009E` has none either: it runs the callbacks of `interruptOnChange()` and the like from `poll()`, as on Arduino.

`SteamiDaplinkBridge` and `SteamiDaplinkFlash` have no event. Several fibers may use them: create one bridge for the whole program and give it to everything that needs it. A command and its answer stay together, the other fibers that want the bridge wait, and the rest of the program runs meanwhile, even while the DAPLink chip erases its flash.

`SteamiConfig` keeps the settings of the board in the config zone. Call `load()` and `save()` from one fiber: `save()` erases the zone, then writes it.

[`tests/codal/app/main.cpp`](../tests/codal/app/main.cpp) is a complete program.

## Microphone

`SteamiIMP34DT05` takes no bus. An interrupt filters the sound and measures its level every millisecond, as on Arduino: it takes about a sixth of the processor at 32 MHz.

- Do not use `STM32SAI` nor `MP34DT01` of codal-stm32 in the same program: they configure the same SAI1.
- DMA1 channel 1 belongs to the microphone. Jacdac uses the channels 2 and 3.
- `read()` gives the samples: the buffer holds 64 ms. The callback of `onReceive()` runs in the interrupt: it must not sleep.
- `begin()` writes `DMA Init: 0x00` on the serial port: this line comes from codal-stm32.

## Displays

A display takes its bus and its pins, then has the methods of the Arduino class:

```cpp
#include <SteamiGC9A01.h>  // the display of the V1c

SteamiGC9A01 display(steami.spiInt, steami.io.misoDisplay, steami.io.resetDisplay, steami.io.csDisplay);

display.begin();
display.fill(GC9A01_BLACK);
display.text("Hello", 90, 116, GC9A01_WHITE);
display.show();
```

- `begin()` of `SteamiGC9A01` takes 115 200 bytes in one block, more than half of the RAM. Call it early: without this memory, CODAL stops the program (panic) and `begin()` does not return `false`.
- `SteamiSSD1327`, the display of the V1a/V1b, takes the same pins. Its constructor takes 8192 bytes: build it only on these boards.
- `show()` returns when the image is sent. The other fibers do not run meanwhile. `showRows()` sends a part of the image, faster.
- `SteamiDisplaySpi.h` holds what the displays share. It sends a block without a copy when `codal::STM32SPI` has `transfer(data, length)`. Otherwise it sends chunks of 256 bytes, at 8 MHz at most: the image is right, `show()` is slower.

## Rules

- Addresses are on 7 bits, as on Arduino. `SteamiI2cDeviceCodal.cpp` alone converts them.
- A CODAL class has no register and no computation: they belong to the core.
- `SteamiSampler` holds what the sensors share for the events: a class only reads its chip and sends its events.
- Use a driver from one fiber, never from an interrupt or an idle callback.
- The build compiles only the drivers listed in `STEAMI_DRIVERS`, in [`CMakeLists.txt`](../CMakeLists.txt).

## Testing

```bash
make test-codal        # on the computer, with fakes for CODAL
make test-codal-asan   # the same with the sanitizers
make codal-build       # with the real CODAL, in Docker: build/codal/STM32.hex
```
