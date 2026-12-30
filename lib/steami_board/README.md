# STeaMi Board

Arduino/C++ board layer for the STeaMi: it detects which release you hold
(**V1a**, **V1b** or **V1c**), builds each sensor driver once for everybody,
and explains problems with short coded messages.

## Hardware

* No chip of its own: it reads the board revision from the DAPLink config
  zone (`0x3B`) and probes the sensors on the **internal** I2C bus.
* Chips probed by ID: BME280 (`0x76`, V1c), WSEN-HIDS (`0x5F`),
  WSEN-PADS (`0x5D`) and APDS-9960 (`0x39`) (V1a/V1b).
* The global object is called `Steami`. It touches no hardware until
  `begin()` (or the first accessor) is called.

## Quick start

With the `STeaMi` Library Manager package, `#include <SteamiBoard.h>` (or
`#include <STeaMi.h>`) is enough:

```cpp
#include <SteamiBoard.h>

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {}

    Steami.begin();
    Steami.printInfo();
}

void loop() {}
```

It prints the release, where the answer comes from, and the I2C chips of that
release, each one `OK`, `not responding` or `not tried`. "Not tried" means that
no function used that chip yet. The [`BoardInfo`](examples/BoardInfo/) example
claims every candidate chip of every function first
(`Steami.claim(steamiRoute(release, function, i))` until it returns `NONE`), so
each line shows whether the chip really answers, even on an unknown release.

## Examples

The examples use the function classes and the screen, never a driver directly:
the same sketch runs on a V1a, a V1b or a V1c.

| Example | What it does | Try it |
|---------|--------------|--------|
| [`Temperature`](examples/Temperature/) | Print the temperature once per second: BME280 on a V1c, WSEN-HIDS (then WSEN-PADS) on a V1a/V1b, with the board calibration applied. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/environnement/temperature) |
| [`Humidity`](examples/Humidity/) | Print the relative humidity once per second: BME280 on a V1c, WSEN-HIDS on a V1a/V1b. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/environnement/humidite) |
| [`Pressure`](examples/Pressure/) | Print the pressure in hPa and the altitude in metres once per second: BME280 on a V1c, WSEN-PADS on a V1a/V1b. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/environnement/pression) |
| [`Distance`](examples/Distance/) | Print the distance measured by the VL53L1X once per second, in millimetres. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/distance-lumiere/distance) |
| [`Battery`](examples/Battery/) | Print the battery charge, voltage, current, capacity (left and full, in mAh), health, temperature and time left of the BQ27441 gauge once per second. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/batterie-son/batterie) |
| [`Accelerometer`](examples/Accelerometer/) | Print the ISM330DL acceleration in g five times per second, with its norm and the shake flag. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/mouvement/accelerometre) |
| [`Gyroscope`](examples/Gyroscope/) | Print the ISM330DL angular speed in degrees per second five times per second. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/mouvement/gyroscope) |
| [`Buttons`](examples/Buttons/) | Print each press and release of the seven buttons (A, B, MENU and the D-PAD). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/entrees-sorties/boutons) |
| [`Microphone`](examples/Microphone/) | Print the IMP34DT05 sound level in dB SPL five times per second, with the peak and the dominant frequency. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/batterie-son/microphone) |
| [`Magnetometer`](examples/Magnetometer/) | Print the LIS2MDL magnetic field in microtesla twice per second. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/mouvement/magnetometre) |
| [`Compass`](examples/Compass/) | Print the LIS2MDL heading and direction twice per second, board flat and screen up. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/mouvement/boussole) |
| [`Light`](examples/Light/) | Print the APDS-9960 light level twice per second (V1a/V1b; a V1c reports E20). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/distance-lumiere/lumiere) |
| [`Color`](examples/Color/) | Print the colour measured by the APDS-9960 twice per second (V1a/V1b; a V1c reports E20). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/distance-lumiere/couleur) |
| [`Proximity`](examples/Proximity/) | Print the VL53L1X proximity (255 minus the distance in mm, higher when closer) five times per second and say when something is near (every release). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/distance-lumiere/proximite) |
| [`Gesture`](examples/Gesture/) | Print each hand gesture seen by the APDS-9960 (V1a/V1b; a V1c reports E20). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/distance-lumiere/gestes) |
| [`Drawing`](examples/Drawing/) | Draw the primitives gallery of `SteamiDisplay` on the screen: arcs, accented text, rectangles, a disc, a triangle and a line. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/ecran/formes) |
| [`ScreenHelloWorld`](examples/ScreenHelloWorld/) | The smallest screen example: a title, a counter going up once a second with its label, and two lines below. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/ecran/bonjour) |
| [`ScreenScroll`](examples/ScreenScroll/) | Scroll a long text across the middle of the screen, then another one in green and faster, as MicroPython's scroll_text.py. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/ecran/texte-defilant) |
| [`ScreenTemperature`](examples/ScreenTemperature/) | Show the temperature on the screen (mockup 01). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/ecran/temperature) |
| [`ScreenBattery`](examples/ScreenBattery/) | Show the battery charge, a bar and the voltage on the screen (mockup 02). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/ecran/batterie) |
| [`ScreenComfort`](examples/ScreenComfort/) | Show temperature and humidity side by side, with a comfort verdict (mockup 03). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/ecran/confort) |
| [`ScreenGauge`](examples/ScreenGauge/) | Show the VL53L1X distance on a round gauge (mockup 04). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/ecran/jauge) |
| [`ScreenSoundLevel`](examples/ScreenSoundLevel/) | A sound level meter: the microphone level on a round gauge from 30 to 100 dB SPL. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/ecran/sonometre) |
| [`ScreenCompass`](examples/ScreenCompass/) | Show a compass rose with its needle (mockup 07). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/ecran/boussole) |
| [`ScreenWatch`](examples/ScreenWatch/) | Show an analog watch (mockup 09). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/ecran/montre) |
| [`ScreenFaces`](examples/ScreenFaces/) | Show the sixteen faces one after the other, full size then compact, as MicroPython's face_gallery.py (mockup 08). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/ecran/visages) |
| [`ScreenGraph`](examples/ScreenGraph/) | Show a graph of the last 20 readings of a sensor (mockup 05). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/ecran/graphe) |
| [`ScreenMenu`](examples/ScreenMenu/) | Show a menu moved with the D-PAD (mockup 06). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/ecran/menu) |
| [`BoardInfo`](examples/BoardInfo/) | Print the detected release, where the answer comes from, and whether each I2C chip of the release answers. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/carte/reconnaitre-la-carte) |
| [`Pads`](examples/Pads/) | Read the crocodile pad P24 and drive P28 with `SteamiPad`: an LED on P28 lights while P24 is grounded, and the buzzer beeps once (100 ms) each time the contact is made. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/entrees-sorties/pads) |
| [`DewPoint`](examples/DewPoint/) | Print the relative humidity and the dew point once per second. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/environnement/point-de-rosee) |
| [`CompassCalibration`](examples/CompassCalibration/) | Calibrate the compass on a press on A and save the calibration in the board config, so that it stays after a reset (B calibrates without saving). Modifies the board. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/mouvement/calibration-boussole) |
| [`Orientation`](examples/Orientation/) | Print the face or the edge of the board that points down (`SCREEN_UP`, `TOP_EDGE_DOWN`...) each time it changes. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/mouvement/orientation) |
| [`FreeFall`](examples/FreeFall/) | Beep and count each free fall of the board with `isFalling()`. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/mouvement/chute-libre) |
| [`UsbFile`](examples/UsbFile/) | Log the temperature to `TEMP.CSV`, the file of the STeaMi USB drive, every 5 seconds for one minute. Modifies the board: it replaces the content of that file. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/carte/fichier-usb) |
| [`Led`](examples/Led/) | Light the RGB LED in red, green, then blue, then make the blue blink with `toggle()`. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/entrees-sorties/led) |
| [`Radio`](examples/Radio/) | Advertise a counter over BLE and print the STeaMi boards heard nearby, strongest signal first, with their counter and signal strength. Run it on two boards or more (MicroPython boards running `radio.py` too). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/carte/radio) |
| [`RadioMessages`](examples/RadioMessages/) | Send messages between boards over BLE: the radio name and an activity icon on the screen, button A sends `("ping", n)`, each message received is printed with its sender and the last one is shown on the screen. Run it on two boards or more (MicroPython boards running `radio_messages.py` too). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/carte/radio-messages) |
| [`Crypto`](examples/Crypto/) | Encrypt a sentence with a Caesar shift of 3 and decrypt it, generate an RSA key pair from two 8-bit primes, encrypt `saucisse` and decrypt it: printed on the serial monitor, shown page by page on the screen (A). | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board/carte/crypto) |

Each example is explained, and can be flashed from the browser, on the [STeaMi wiki](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board).

### Building an example

```bash
make list-examples DRIVER=steami_board
make flash-steami_board/BoardInfo
```

This builds, uploads, and opens the serial monitor at 115200 baud. Swap
`flash-` for `capture-` to reliably capture the first lines printed at boot:

```bash
make capture-steami_board/BoardInfo DURATION=30
```

## API

| Method | Description |
|--------|-------------|
| `bool begin()` | Detect the release once. `false` when it stays `UNKNOWN`. |
| `bool begin(SteamiRelease forced)` | Force the release (highest precedence, no I2C traffic). `UNKNOWN` is the same as `begin()`. |
| `SteamiRelease release()` | The release (`UNKNOWN`, `V1A`, `V1B`, `V1AB`, `V1C`); detects it on the first call. |
| `const char* releaseName()` | `"V1a"`, `"V1b"`, `"V1a/V1b"`, `"V1c"` or `"unknown"`. |
| `bool isV1c()` / `bool isV1ab()` | Release tests. `isV1ab()` is true for V1a, V1b and V1a/V1b. |
| `SteamiOrigin origin()` | Where the release comes from; detects it on the first call. |
| `int32_t revision()` | Revision code read from the config zone, even when it is not valid; `-1` when none was read (no config zone, no revision in it, release forced before any detection). Detects the release on the first call. |
| `bool isPrototype()` | Valid revision with schematic index 0; detects the release on the first call. |
| `uint8_t schematicIndex()` | Units digit of a valid revision, `0xFF` when there is none; detects the release on the first call. |
| `bool has(SteamiFunction f)` | True when a chip on this release serves the function (`TEMPERATURE`, `HUMIDITY`, `PRESSURE`, `DISTANCE`, `ACCELEROMETER`, `GYROSCOPE`, `MAGNETOMETER`, `COMPASS`, `LIGHT`, `COLOR`, `GESTURE`, `PROXIMITY`, `BATTERY`, `BUTTONS`, `PADS`, `SCREEN`, `MICROPHONE`, `USB_FILE`). |
| `SteamiDaplinkBridge* daplinkBridge()` | The DAPLink bridge the board shares (the one `config()` reads through), built on the first call; `nullptr` when it does not answer, checked at each call. `end()` destroys it: call this again rather than keeping the pointer. |
| `SteamiConfig* config()` | Load the board config on demand (once; detection may already have loaded it) and return it, the same pointer afterwards; works after a forced release. `nullptr` without a config zone. MicroPython twin: `Steami.config()`. |
| `SteamiStatus claim(SteamiChip c)` | Build the driver of a chip on the first call and begin it once. `OK` or `NOT_RESPONDING` for the nine I2C chips, `NOT_STARTED` for the displays: they go through `beginDisplay()`. |
| `bool built(SteamiChip c)` | True when the driver of the chip is constructed. |
| `bme280()`, `wsenHids()`, `wsenPads()`, `apds9960()`, `ism330dl()`, `lis2mdl()`, `vl53l1x()`, `bq27441()`, `mcp23009e()` | The shared driver of a chip, `nullptr` unless `claim()` gives `OK`. |
| `void printInfo()` | Through the logger: the banner (unless the logger already delivered it), the I2C chips of the release, the screen line `<chip> screen <state>`, then the last message (unless the logger already delivered it). |
| `void printInfo(Print& out)` | A full report to `out`: always the banner, the I2C chips of the release, the screen line `<chip> screen <state>`, then the last message unless the logger already delivered it. |
| `void setLogger(void (*log)(const char*))` | Where messages go; `nullptr` keeps the library silent. |
| `const char* lastError()` | The last message reported, `""` when none. |
| `void report(const char* who, SteamiStatus s, const char* detail, uint8_t code)` | Store and log a coded message (once per pair). `who` must be a literal. |
| `TwoWire& wire()` | The internal I2C bus; begins it the first time, at 100 kHz. |
| `SPIClass& spi()` | The internal SPI bus, the one of the display. Not begun: the driver of the display does it. |
| `const SteamiBoardPins& pins()` | The pins the board layer uses. |
| `void end()` | Destroy the shared drivers, free the screen buffer and forget reported messages. The logger is kept. |
| `SteamiDisplayBackend* display()` | The backend of the screen of the release, built but not begun; `nullptr` on an unknown board. |
| `void setDisplayBackend(SteamiDisplayBackend& b)` | Use `b` as the screen (tests, other panels). Ignored once `beginDisplay()` ran, until `end()`. |
| `SteamiStatus beginDisplay()` | Begin the screen once and keep the result: `OK`, `UNKNOWN_BOARD` or `NO_MEMORY`. |

Free functions: `steamiDecodeRevision(int32_t)`, `steamiRoute(release,
function, candidate)`, `steamiChipName(chip)`, `steamiChipAddress(chip)`,
`steamiDisplayStateText(status)` (`"OK"`, `"not started"`, `"unknown board"`,
`"no memory"`), `steamiShowIdleEyes()` and `steamiForceRelease(release)` (used
by the `#define` mechanism, do not call it).

### Pads on the expander

The crocodile pads P28, P29, P24 and P25 are GPIO 0 to 3 of the MCP23009E, not
pins of the MCU. `STEAMI_PAD_P28`, `STEAMI_PAD_P29`, `STEAMI_PAD_P24` and
`STEAMI_PAD_P25` (in `SteamiTypes.h`) give their GPIO number. `SteamiPad`
drives one of them through the expander driver the board shares with
`SteamiButtons` (see Function classes); the [`Pads`](examples/Pads/) example
reads one pad and drives another:

```cpp
SteamiPad contact(STEAMI_PAD_P24);
contact.setInput();  // with the pull-up
contact.read();      // 0 when grounded, 1 when open, 0 when unavailable
```

The shared driver gives the same with the expander registers:

```cpp
SteamiMCP23009E* expander = Steami.mcp23009e();  // nullptr when it does not answer
expander->setup(STEAMI_PAD_P24, MCP23009_DIR_INPUT, MCP23009_PULLUP);
expander->getLevel(STEAMI_PAD_P24);  // MCP23009_LOGIC_LOW when grounded
```

The expander outputs are open-drain: they sink current (25 mA at most per pin)
but do not source it. Wire a load such as an LED from 3V3 to the pad and drive
the pad `MCP23009_LOGIC_LOW` (`write(false)` with `SteamiPad`) to turn it on.

The MicroPython names are `steami.PAD_P24`...

## Detection order

`begin()` detects the release once; later calls make no I2C traffic.

1. **Forced**: the runtime call `Steami.begin(SteamiRelease::V1C)` wins over
   `#define STEAMI_BOARD_V1C` (before the `#include`, or as a build flag).
2. **Board revision** stored in the DAPLink config zone, only when the
   firmware has a config zone (see the `steami_config` library).
3. **I2C probing** by chip ID: BME280 (`0x76`) means V1c; WSEN-HIDS (`0x5F`),
   WSEN-PADS (`0x5D`) or APDS-9960 (`0x39`) means V1a/V1b.

`origin()` tells which source gave the answer (`FORCED_RUNTIME`,
`FORCED_DEFINE`, `CONFIG` or `PROBE`, `NONE` when the release is unknown).

## Revision code

The revision stored in the config zone is a decimal code: the hundreds are
the generation, the tens the release (1 = a, 2 = b, 3 = c) and the units the
schematic index (0 = prototype).

| Code | Board |
|------|-------|
| 110  | V1a prototype |
| 111  | V1a, index 1 (A1) |
| 120  | V1b prototype |
| 121  | V1b, index 1 (B1) |
| 130  | V1c prototype |
| 131  | V1c, index 1 (C1) |

`steamiDecodeRevision()` decodes a code (valid codes are 100 to 999 with
generation 1 and release 1 to 3). A missing revision gives no error code: the
sensors are probed instead, and the banner ends with
`, no revision in the board config`, for example
`[STeaMi] Board V1c (detected: BME280 at 0x76, no revision in the board config)`,
so an unconfigured board is told apart from a DAPLink without a config zone.
Writing the revision with `steami_config` makes the board read its release
from the zone. An invalid one (for example the old example value `3`)
gives `E02`, then the sensors are probed.

## Forcing a release

Without a config zone and without the sensors answering, the release stays
`UNKNOWN` (message `E01`). Force it:

```cpp
#define STEAMI_BOARD_V1C   // or STEAMI_BOARD_V1B, STEAMI_BOARD_V1A
#include <SteamiBoard.h>
```

or at run time, which has the highest precedence:

```cpp
Steami.begin(SteamiRelease::V1C);
```

A forced release makes no I2C traffic.

## Idle eyes at boot

Before `setup()` runs, `initVariant()` shows the STeaMi idle eyes on the round
screen (yellow arcs on black on the V1c GC9A01, white arcs on black on the
V1a/V1b SSD1327), matching MicroPython's boot screen:

* Works for every sketch that links `steami_board` (including sketches that
  never use the screen, so the panel does not stay black or keep the previous
  image).
* Streams row by row from the stack with no heap allocation and no dependency
  on `SteamiDisplay` or `SteamiScreen`.
* Silent on `Serial` and leaves `Steami` detection and driver state untouched;
  sketches that draw on the screen overwrite it normally on their first
  `show()`.
* Respects `#define STEAMI_BOARD_V1C` / `V1B` / `V1A` (no I2C probe when
  forced).

Define `STEAMI_NO_BOOT_EYES` before `#include <STeaMi.h>` (or
`#include <SteamiBoard.h>`) to skip the boot screen and avoid touching I2C or
SPI before `setup()`:

```cpp
#define STEAMI_NO_BOOT_EYES
#include <STeaMi.h>
```

You can also draw the idle eyes again at any time with `steamiShowIdleEyes()`.

## Messages

Messages look like `[STeaMi] <who>: <detail> (Exx)`. Each one is logged once
per (class, code); `lastError()` keeps the last one. A message too long for
`lastError()` loses the end of its detail, never its code. `printInfo()` shows
the last message again only when the logger did not deliver it (no logger, or
`Serial` not started yet).

| Code | Text |
|------|------|
| `E01` | `cannot tell which STeaMi this is: no V1a/V1b or V1c sensor answered. Add #define STEAMI_BOARD_V1C (or V1B, V1A) before #include <STeaMi.h>.` |
| `E02` | `unknown board revision <n> in the board config. Update the STeaMi library; the board is detected from its sensors instead.` |
| `E03` | `two different STEAMI_BOARD_ defines in this sketch. Keep only one, before #include <STeaMi.h>.` |

The default logger prints on `Serial` only once `Serial` is started
(`if (Serial)`). `Steami.setLogger(nullptr)` silences the library, and
`Steami.setLogger(myFunction)` sends the lines elsewhere.

## Function classes

Sixteen classes read a function without you choosing a chip:
`SteamiTemperature`, `SteamiHumidity`, `SteamiPressure`, `SteamiDistance`,
`SteamiBattery`, `SteamiAccelerometer`, `SteamiGyroscope`,
`SteamiMagnetometer`, `SteamiCompass`, `SteamiLight`, `SteamiColor`,
`SteamiGesture`, `SteamiProximity`, `SteamiButtons`, `SteamiPad` and `SteamiMicrophone`. They pick the chip of the release
(V1a/V1b or V1c) and share the driver the board already built. Each has a
ready-to-run example in [`examples/`](examples/).

Each example is explained, and can be flashed from the browser, on the [STeaMi wiki](https://wiki.steami.cc/docs/software/arduino/reference/exemples/steami-board).

```cpp
#include <SteamiTemperature.h>

SteamiTemperature temperature;

void setup() {
    Serial.begin(115200);
    temperature.begin();
}

void loop() {
    Serial.println(temperature.read());
    delay(1000);
}
```

| Class | V1a / V1b | V1c |
|-------|-----------|-----|
| `SteamiTemperature` | WSEN-HIDS, then WSEN-PADS | BME280 |
| `SteamiHumidity` | WSEN-HIDS | BME280 |
| `SteamiPressure` | WSEN-PADS | BME280 |
| `SteamiDistance` | VL53L1X | VL53L1X |
| `SteamiProximity` | VL53L1X | VL53L1X |
| `SteamiBattery` | BQ27441 | BQ27441 |
| `SteamiAccelerometer` | ISM330DL | ISM330DL |
| `SteamiGyroscope` | ISM330DL | ISM330DL |
| `SteamiMagnetometer` | LIS2MDL | LIS2MDL |
| `SteamiCompass` | LIS2MDL | LIS2MDL |
| `SteamiLight` | APDS-9960 | none (`E20`) |
| `SteamiColor` | APDS-9960 | none (`E20`) |
| `SteamiGesture` | APDS-9960 | none (`E20`) |
| `SteamiButtons` | MCP23009E (D-PAD) and MCU pins (A, B, MENU) | same |
| `SteamiPad` | MCP23009E (pads P24, P25, P28, P29) | MCP23009E |
| `SteamiMicrophone` | IMP34DT05 (PDM, not I2C) | IMP34DT05 (PDM, not I2C) |

When the release is unknown, every candidate is tried (for the temperature:
BME280, WSEN-HIDS, then WSEN-PADS). The altitude of `SteamiPressure` comes from
`SteamiBME280::altitudeFromPressure` on every release.

### Common shape

Every class has the same methods:

| Method | Description |
|--------|-------------|
| `explicit SteamiXxx(SteamiBoard& board = Steami)` | Stores the address of the board only; touches no hardware. |
| `bool begin()` | Claims the chip; `false` with one message when it does not answer. Idempotent. |
| `bool isAvailable() const` | True once `begin()` succeeded. |
| `SteamiStatus status() const` | `OK`, `NOT_STARTED`, `NOT_RESPONDING`, `NOT_ON_THIS_BOARD`, `NO_MEMORY` or `UNKNOWN_BOARD`. |
| `const char* error() const` | A short text for the status (`"no answer"`, `"not on this board"`, ...), `""` when `OK`. |
| `const char* chip() const` | The chip in use (`"BME280"`, `"WSEN-HIDS"`, ...), `""` when none. |

A read before `begin()` calls `begin()`. After a failure, the reads return
their "unavailable" value without any bus traffic and without printing again.

| Class | Reads | Value when unavailable |
|-------|-------|------------------------|
| `SteamiTemperature` | `read()` in degrees Celsius, `setOffset(c)` | `NAN` |
| `SteamiHumidity` | `read()` in %RH, `dewPoint()` in degrees Celsius | `NAN` |
| `SteamiPressure` | `read()` in hPa, `altitude(seaLevelHpa = 1013.25f)` in metres | `NAN` |
| `SteamiDistance` | `read()` in mm, `cm()`; `setFast()`, `true` once done | `-1` (`NAN` for `cm()`), `false` |
| `SteamiProximity` | `read()`, 255 minus the distance in mm (0 at 255 mm and beyond), `isNear(thresholdMm = 100)` | `0`, `false` |
| `SteamiBattery` | `percent()`, `voltage()` in V, `current()` in mA, `isCharging()`, `capacity()` (left) and `fullCapacity()` (when full) in mAh, `health()` in %, `temperature()` in degrees Celsius, `minutesLeft()` | `0`, `NAN`, `0`, `false`, `0`, `0`, `0`, `NAN`, `-1` |
| `SteamiAccelerometer` | `read()` as a `SteamiVector` in g, `x()`, `y()`, `z()`, `strength()`, `isShaken(g = 2.0f)`, `isFalling(thresholdG = 0.3f)`, `orientation()` | `NAN` (all three axes and `strength()`), `false`, `false`, `""` |
| `SteamiGyroscope` | `read()` as a `SteamiVector` in degrees per second, `x()`, `y()`, `z()` | `NAN` |
| `SteamiMagnetometer` | `read()` as a `SteamiVector` in uT, `x()`, `y()`, `z()`, `strength()`, `calibrate(seconds = 12, save = false)` | `NAN`, `false` for `calibrate()` |
| `SteamiCompass` | `heading()` in degrees, `headingTiltCompensated()`, `direction()`, `setDeclination(deg)`, `calibrate(seconds = 12, save = false)` | `NAN`, `""`, `false` for `calibrate()` |
| `SteamiLight` | `read()`, the raw clear count of the sensor | `0` |
| `SteamiColor` | `read(r, g, b)` (raw counts, returns whether it worked), `red()`, `green()`, `blue()`, `rgb()` (hue of the object, largest channel 255) | `false`, `0`, `STEAMI_BLACK` |
| `SteamiGesture` | `read(timeoutMs = 0)` gives `NONE`, `LEFT`, `RIGHT`, `UP`, `DOWN`, `NEAR` or `FAR`; `SteamiGesture::name(d)` | `NONE` |
| `SteamiButtons` | `isPressed(b)`, `wasPressed(b)`, `wasReleased(b)`, `getPresses(b)`, `waitForPress(timeoutMs = 0)` with `SteamiButton::A`, `B`, `MENU`, `UP`, `DOWN`, `LEFT`, `RIGHT` | `false`, `NONE` |
| `SteamiPad` | `SteamiPad(pad)` with `STEAMI_PAD_P24`, `P25`, `P28` or `P29`; `setInput(pullup = true)`, `setOutput()`, `read()` (0 or 1), `write(value)` | `false`, `0` |
| `SteamiMicrophone` | `read()` in dB SPL, `dbfs()`, `peak()` (0 to 32768), `levelReady()`, `isLoud(thresholdDb = 70.0f)`, `frequency(minDb = 50.0f)` in Hz, `readInto(samples, count)`; `setWindow(ms)`, `setVolume(v)`, `setOffset(db)` and their getters; `end()` | `NAN`, `NAN`, `0`, `false`, `false`, `NAN`, `0` |

* `SteamiDistance`: `-1` means no valid measure (no target, weak or doubtful
  signal), a timeout, or an unavailable sensor; a true 0 mm reading reads as
  `-1` too. `setFast()` makes the sensor measure about 26 times per second
  instead of about 5, up to about 1.3 m, to follow a moving object. Each
  `read()` or `cm()` then waits for the next measure (about 40 ms), so the loop
  needs no `delay()` and never gets the same measure twice:

  ```cpp
  SteamiDistance distance;

  void setup() {
      Serial.begin(115200);
      distance.setFast();
  }

  void loop() {
      const int mm = distance.read();
      Serial.print(millis());
      Serial.print(' ');
      Serial.println(mm);
  }
  ```

  `SteamiProximity` reads the same sensor: it becomes fast too, and a sketch
  that reads both in a loop shares the measures between them. After a pause in
  the sketch, the first `read()` can give a measure made at the beginning of
  the pause. The setting lasts until the program ends, as `set_fast()` in
  MicroPython; `Steami.vl53l1x()->begin()` goes back to the default settings.
* `SteamiBattery`: `isCharging()` is `current() > 0`. `capacity()` is the
  RemainingCapacity of the gauge and `fullCapacity()` its FullChargeCapacity,
  both in mAh: the gauge learns the second one over a few charge cycles.
  `health()` is its StateOfHealth (the full capacity against the design
  one, in %) and `temperature()` the battery temperature it measures.
  `minutesLeft()` is `capacity()` / |`current()`| x 60 while the battery
  discharges (`current()` < 0), up to 32767, and `-1` otherwise (charging,
  full, no battery) or when unavailable: an estimate at the present average
  current.
* `SteamiHumidity`: `dewPoint()` is the Magnus formula of
  `SteamiBME280::dewPointFrom()` on `read()` and the board temperature, the
  value of `SteamiTemperature::read()` (the temperature calibration of the
  board config included, the offset of another object not), as `dew_point()`
  in MicroPython. It reads the humidity first, then the temperature, through
  the shared drivers; `NAN` when either is unavailable, and a missing
  temperature sensor is reported under the `SteamiTemperature` name.
* `SteamiAccelerometer`: `begin()` sets the shared ISM330DL to +-8 g, so a
  sketch that reads the chip itself through `Steami.ism330dl()` sees that
  range once the class began. `strength()` is the norm of the three axes.
  `isFalling()` is `strength()` below the threshold: about 0 g in free fall,
  1 g at rest, from one reading like `isShaken()`. `orientation()` gives the
  face or the edge that points down, from `SteamiISM330DL::orientation()`:
  `"SCREEN_UP"`, `"SCREEN_DOWN"`, `"TOP_EDGE_DOWN"`, `"BOTTOM_EDGE_DOWN"`,
  `"LEFT_EDGE_DOWN"`, `"RIGHT_EDGE_DOWN"`, or `"MOVING"` when no axis reads
  more than 0.75 g.
* `SteamiGyroscope` and `SteamiAccelerometer` share the ISM330DL;
  `SteamiMagnetometer` and `SteamiCompass` share the LIS2MDL;
  `SteamiDistance` and `SteamiProximity` share the VL53L1X. Each shared
  driver is built once.
* `SteamiMagnetometer`: the values are in uT. The hard-iron offset is removed
  only after a calibration (the `cm` key in the board config, or
  `calibrate()`); before that the values include the board's own field and can
  be much larger than the Earth's 25 to 65 uT. Hard iron only: the `sx`, `sy`
  and `sz` scales are not applied to these values. `SteamiCompass::heading()`
  uses the `sx`, `sy` and `sz` scales as well as the offsets.
  A failed I2C read of the field returns `NAN` on every axis, and
  `SteamiCompass::heading()` returns `NAN` too (`direction()` returns `""`).
  `calibrate(seconds)` is a min/max calibration done in RAM: turn the board in
  every direction meanwhile. It is lost on reset; the `cm` key of the board
  config (see Calibration) is applied automatically. `calibrate(0)` does
  nothing. `calibrate(seconds, true)` also saves it as `cm` in the board
  config, so that it is applied again after a reset
  (`steamiSaveMagnetometerCalibration()`). That modifies the board: `save()`
  erases and rewrites the whole config zone, so the zone is read again first
  and its other settings are kept, and a zone that does not hold valid JSON is
  left as it is. Nothing is saved when an axis was not turned enough
  (`SteamiConfig::unturnedMagnetometerAxis()`), nor when the zone reads empty
  although the board found settings in it (a failed read looks empty). When a
  `save()` may have erased the zone, it is saved again at once. Same checks as
  `Compass.calibrate()` in MicroPython. `calibrate()`
  returns `true` only when the calibration was measured with every axis turned
  enough (and, with `save`, written to the config zone), with or without
  `save`: `false` for `0`, when unavailable, when a read failed, when an axis
  was not turned enough (the measure stays in the driver, nothing is saved)
  or when the save was refused, as `calibrate()` in MicroPython.
* `SteamiCompass`: see Heading convention below. `calibrate()` is the same as
  the magnetometer one, `setDeclination(deg)` adds the magnetic declination
  and may be called before `begin()`.
* `SteamiLight` and `SteamiColor` give raw counts of the APDS-9960, not lux.
  `SteamiColor::rgb()` scales them so that the largest channel is 255: it gives
  the hue of the object, not its brightness (see Colours).
* `SteamiProximity` reads the VL53L1X through the driver it shares with
  `SteamiDistance`, in the same way: `read()` is `255 - mm`, so it grows as an
  object comes closer and is `0` at 255 mm and beyond, with no target (a 0 mm
  result counts as none, as for `SteamiDistance`) or when the sensor is
  unavailable. `isNear(thresholdMm)` is true when a valid target is closer
  than the threshold (100 mm by default). The raw infrared proximity of the
  APDS-9960 (V1a/V1b) stays available through the `apds9960` driver
  (`proximity()`).
* `SteamiLight`, `SteamiColor` and `SteamiGesture` interfere: `SteamiGesture`
  `begin()` turns the gesture engine on, and the chip serves the gesture
  first: it measures no light while a hand is over the sensor. Past half a
  second, a light or colour reading pauses the gestures for a new measurement
  (0.2 s, up to about a second for the first one after the hand appeared).
* `SteamiButtons`: A, B and MENU are read on MCU pins and always work. The four
  D-PAD arrows are on the MCP23009E: when it does not answer, `begin()` returns
  `false` with one message but A, B and MENU still work and the arrows read as
  released. A change is taken at once and the bounces of the next 20 ms are
  ignored. A tap made between two calls is caught whatever the time between
  them ([issue #251](https://github.com/steamicc/arduino-steami-lib/issues/251),
  [issue #341](https://github.com/steamicc/arduino-steami-lib/issues/341)):
  * A, B and MENU: `begin()` attaches an interrupt (`CHANGE`) to each pin. A tap
    made between two calls gives, at the next call, `wasPressed()` and
    `wasReleased()` true and `isPressed()` false.
  * D-PAD: each call reads the latch of the expander (`interruptEvent()`), which
    keeps the first change since the previous read, and takes that change at
    once. The latch does not keep the time of the change: once a read changed
    the D-PAD, the call reads it again 20 ms later and only the level then
    counts, so a contact bounce made just after a read is not a new tap. That
    call takes 20 ms more (40 ms at most). A tap made between two calls then
    gives the same as on A, and a release is reported by the call that reads
    it. When that read found a whole tap (pressed, then released), a press
    found 20 ms later is a second tap if the button was still released 5 ms
    after the read; pressed again within those 5 ms, it is taken for a bounce
    of the first press. `SteamiButtons` follows the D-PAD pins with
    `SteamiMCP23009E::watchChanges()`, a callback the sketch does not replace:
    the pad callbacks a sketch registers on `Steami.mcp23009e()`, on the
    D-PAD pins too, still run, and `disableInterrupt()` on a D-PAD pin stops
    only the callbacks of the sketch. Such a callback gets every raw edge of
    the expander, without the debounce of `SteamiButtons`: it can see more
    presses than `getPresses()` when a contact bounces. Use `SteamiButtons` to
    count presses. After a `reset()` of the expander, or
    after `powerOn()` following a `powerOff()`, the next call sets the D-PAD
    up again, calls made while the expander was off included (the D-PAD then
    reads released). When a bus error stops that call from reading the level
    of the D-PAD, the next call reads it again: a held direction is not taken
    as released meanwhile.
  * The D-PAD is one lever: released from one direction, it can touch the
    opposite one for a moment. A press found in the read that releases another
    direction counts only if it is still there 20 ms later.
  * `wasPressed()` and `wasReleased()` are flags: several presses (or
    releases) made between two calls give one, and presses nobody reads are
    not reported later more than once. `getPresses()` counts every press since
    its last call for that button and sets the count to zero, like
    `get_presses()` on the micro:bit (it stops at 255 and does not depend on
    `wasPressed()`): use it to count taps with a slow loop. Two D-PAD taps made
    between two reads of the expander still give one press: the chip latches
    only the first change. With several `SteamiButtons` objects, the taps made
    between two calls go to the one started or called last; every object
    follows the levels of all the buttons.
  * The board leaves EXTI line 0 to MENU: `INT_EXPANDER` (PB0) shares it with
    `MENU_BUTTON` (PA0, `USER_BTN`), so the expander is used without its
    interrupt pin. An interrupt the sketch attaches to `A_BUTTON`,
    `B_BUTTON`, `MENU_BUTTON` or another pin of their EXTI line (0, 7, 8)
    replaces the one of `SteamiButtons`: that button is then only sampled at
    each call. On STM32duino 3.1, `detachInterrupt()` on any pin of EXTI lines
    5 to 9 (P1, P2, P7, P10, P12, the Jacdac pins) also turns off the
    interrupts of A (line 7) and B (line 8), until the next `attachInterrupt()`.

  A button held at the first call is not a press, and a tap made between
  `begin()` and the first call is not counted. `waitForPress()` drops the presses
  made before the call, the latched taps included, and returns `NONE` after
  the timeout.
* `SteamiPad`: the pads are open-drain outputs: `write(false)` sinks the pad to
  GND (25 mA at most), `write(true)` releases it. `setOutput()` sets the latch to 1 first: the pad
  becomes a released output, with no pulse to GND. `write()` makes the pad an
  output when this object has not, after setting its level, so the pad does
  not glitch. `read()` gives the level on the pad (an output written `false`
  reads 0; written `true`, it floats unless something pulls it). It reads the GPIO register of the expander, which clears its
  interrupt latch, so it first delivers the D-PAD changes the latch holds
  (`interruptEvent()`): `SteamiButtons` misses no tap. A number that is not
  one of the four pads gives `false` and `0` without any bus traffic, as does
  an expander that does not answer; a bus error makes `read()` give `0`.
* `SteamiMicrophone`: every object shares one `SteamiIMP34DT05` driver, which
  `steamiImp34dt05()` returns too (started, or started again when it was
  stopped; `nullptr` when the microphone sends no sound). The microphone is not
  on the I2C bus: `printInfo()` does not list it and `Steami.claim()` does not
  serve it. `begin()`, or the first reading (`read()`, `dbfs()`, `peak()`,
  `isLoud()`, `levelReady()`, `frequency()`, `readInto()`), starts the driver;
  the settings (`setWindow()`, `setVolume()`, `window()`, `volume()`) never
  do: they are kept and applied at each start, also after `end()` and
  `Steami.end()`.
  * `read()` estimates dB SPL from the datasheet sensitivity (-26 dBFS at
    94 dB SPL) and the volume: `dbfs() - 20 * log10(2 * volume) + 26 + 94`,
    plus the driver offset and `setOffset()`. The driver offset is the `mi`
    calibration of the board config (see Calibration), 0 without it. It is
    not A-weighted (a low rumble reads louder than on a dB(A) meter). At
    volume 5 (the default) it reads from about 30 dB SPL (the microphone's
    own noise) to 100 dB SPL (digital clipping); `setVolume(1)` for very loud places
    (clipping near 114 dB SPL). At volume 0, `read()` is `NAN` and `dbfs()`
    -120.
  * `read()`, `dbfs()`, `peak()` and `isLoud()` give the last completed
    window: `setWindow(ms)`, 1 to 4000 ms, 100 by default (200 ms for a
    steady meter with `screen.gauge(db, 30, 100)`, 10 to 20 ms to catch
    claps). The first one after `begin()` waits for the first window (at most
    `window()` + 20 ms), the next ones never wait: a loop faster than the
    window gets the same value again.
  * `levelReady()` is one flag of the shared driver: a window completed since
    the last level reading, by any object or through `steamiImp34dt05()`.
    `read()`, `dbfs()`, `peak()` and `isLoud()` clear it, `levelReady()` does
    not.
  * `setOffset(db)` adds to the `read()` of this object only; the window and
    the volume are settings of the shared driver.
  * A new volume applies from the next window: `setVolume()` drops the window
    in progress, so that no window mixes two gains, and the last completed
    window keeps the volume it was measured at (`read()` right after
    `setVolume()` gives the same value as before it). Setting the same volume
    again changes nothing.
  * `frequency(minDb = 50.0f)` records 512 new samples (it blocks about
    35 ms) and returns the strongest frequency, about 1 % accurate (the clock
    is the internal HSI oscillator), or `NAN` when those samples read below
    `minDb` dB SPL, offsets included, and at volume 0. `readInto()` drops the
    waiting samples, then blocks until `count` new ones (16 per millisecond)
    arrived.
  * When the stream stops while the driver runs, the next reading restarts it
    once and waits for its first window. When the stream does not come back,
    that reading gives `NAN`, prints `E10` and `status()` becomes
    `NOT_RESPONDING`. After `powerOff()` or `end()` made
    through `steamiImp34dt05()`, the readings give `NAN`, `0` or `false`
    without restarting it, until the next `begin()`. `Steami.end()` stops the
    microphone too, and `begin()` starts it again. After `end()` of an
    object, its next reading starts it again.
  * A microphone that did not answer (`E10`) is not probed again by the other
    objects nor by `steamiImp34dt05()`: they give `NOT_RESPONDING` and
    `nullptr` at once, and `setVolume()` gives `false`, until `end()`,
    `Steami.end()` or an explicit `begin()`, which probes it again.
* A function that failed is not tried again until the board resets (or
  `Steami.end()`), except the microphone: `end()` of an object or an explicit
  `begin()` probes it again. After plugging in a battery, reset the board.

### The RGB LED

`SteamiLed` drives the RGB LED on three MCU pins (`LED_RED`, `LED_GREEN`,
`LED_BLUE` of the variant), on every release. It has no chip, no `begin()` and
no status: the first call sets the three pins as outputs.

| Method | Description |
|--------|-------------|
| `SteamiLed()` | Touches no hardware. |
| `void on(Color c)` | Turns `SteamiLed::RED`, `GREEN` or `BLUE` on; the other colours stay as they are (two together mix). |
| `void off()` | Turns the three colours off. |
| `void off(Color c)` | Turns one colour off. |
| `void toggle(Color c)` | Turns one colour on when it is off, off when it is on. It reads the pin, so it follows another `SteamiLed` object or a `digitalWrite()`. |

Each colour is on or off: no brightness.

### The file of the USB drive

`SteamiUsbFile` writes the file that the DAPLink chip keeps in its 8 MB
external flash and shows on the STeaMi USB drive, on every release, through the
bridge of the board (`Steami.daplinkBridge()`) and the
[`daplink_flash`](../daplink_flash/README.md) driver.

```cpp
#include <SteamiUsbFile.h>

SteamiUsbFile file;
file.setName("TEMP");          // TEMP.CSV
file.clear();                  // erases the content, the name stays
file.writeLine("seconds,celsius");
```

| Method | Description |
|--------|-------------|
| `explicit SteamiUsbFile(SteamiBoard& board = Steami)` | Stores the address of the board only; touches no hardware. |
| `bool begin()` | `false`, with one `E10` message, when the DAPLink bridge does not answer. Optional: the other methods call it on first use, and after a failure return `false` without bus traffic. `isAvailable()`, `status()`, `error()` and `chip()` (`"DAPLink"`) as in the function classes. |
| `bool setName(const char* name, const char* ext = "CSV")` | Renames the file (the content stays): `name` 1 to 8 characters, `ext` 0 to 3, lower case turned into upper case. Reads the name back. `false` for a name the drive refuses or when the bridge does not answer. |
| `bool writeLine(const char* text)` | Appends `text` and a newline. `false` when not all of it was written (file full, a `0xFF` byte, no bridge). |
| `bool isEmpty()` | `true` when the file holds nothing, for example to write a header only once. `false` when it holds something or when the bridge does not answer. |
| `bool clear()` | Erases the content of the file and checks that it is empty: about 0.4 s for a small file, up to 20 s for a full one. |

The `E10` line reads `[STeaMi] SteamiUsbFile: the DAPLink bridge (I2C 0x3B)
did not answer. Check the board or update its DAPLink firmware. (E10)`.
`SteamiFunction::USB_FILE` is routed to `SteamiChip::DAPLINK` (`"DAPLink"`,
I2C `0x3B`) on every release; `printInfo()` does not list that chip.

`setName()`, `writeLine()` and `clear()` modify the board: the file stays after a reset and after a new
sketch. They do not touch the config zone (board name, calibrations). The DAPLink
chip fixes the name and the size of the file when it builds the USB drive: when it
starts, and after a sketch is copied to the drive. To see the new name and all the
lines, unplug the USB cable **and** the battery, then plug the board back in. Neither
unmounting (ejecting) the drive on the computer and mounting it again (the file keeps its
old name and size, so the lines added since can be cut off, and a file that was empty
stays missing), nor unplugging the USB cable alone while the battery is connected, is
enough. Appending is slow, about 6 to 7 ms per byte. For a file of more than about 4 KB, the board needs
DAPLink 2026-12-25.6 or later: see
[Long files](../daplink_flash/README.md#long-files). A flash failure in the middle of a line is not reported by
the DAPLink firmware: only a full file or a missing bridge make `writeLine()`
return `false`.

### The BLE radio

`SteamiRadio` sends a name and a value over BLE and reads those of the other
boards, without connection, on every release. It is the twin of `steami.Radio`
of [micropython-steami-lib](https://github.com/steamicc/micropython-steami-lib):
the boards of the two languages hear each other. It needs the BLE HCI Layer
wireless stack on the STM32WB55 (`E10` without it,
[how to install it](https://wiki.steami.cc/docs/software/preparer/pile-radio)) and the
[STM32duinoBLE](https://github.com/stm32duino/STM32duinoBLE) library, which
the `STeaMi` package depends on and `platformio.ini` declares.

`STeaMi.h` does not include `SteamiRadio.h`: STM32duinoBLE costs about 40 KB
of flash and 2 KB of RAM to every sketch that links it, even unused. A sketch
with the radio includes the header by name. With PlatformIO, the libraries are
archived and a sketch without the radio does not link STM32duinoBLE, unless
`lib_archive = no`: then it is linked anyway.

```cpp
#include <STeaMi.h>
#include <SteamiRadio.h>

SteamiRadio radio;

void setup() {
    radio.listen();
}

void loop() {
    radio.update();              // often: the radio switches and hears here
    radio.advertise(42);         // name() and an int16
    if (radio.received("STeaMi-S")) {
        Serial.println(radio.value("STeaMi-S"));
    }
}
```

The frame is the one of the BLE scenarios of arduino-steami-sample and
micropython-steami-sample: a non-connectable advertisement with the complete
name (AD `0x09`), then the manufacturer data (AD `0xFF`) without a company ID:
an int16 or an int8, little-endian, or a text (`0x02`, then UTF-8, padded with
NUL to 3 bytes). 31 bytes at most.

| Method | Description |
|--------|-------------|
| `explicit SteamiRadio(SteamiBoard& board = Steami)` | Touches no hardware. |
| `bool begin()` | Starts STM32duinoBLE. `false`, with one `E10` message, without the wireless stack; the other methods then do nothing. Optional: the methods call it on first use. `isAvailable()`, `status()`, `error()` and `chip()` (`"STM32WB55"`) as in the function classes. |
| `String name()` | `"STeaMi-"` and two bytes of the MAC address MicroPython derives from the unique ID of the chip (`"STeaMi-2C72"`), `""` without radio. The same on every start, and the same name as `steami.Radio.name()` on that board. |
| `bool advertise(value, uint8_t size = 2)` | Advertises `name()` and an integer until `stopAdvertising()`: `size` 2 is an int16 (-32768 to 32767), 1 an int8 (-128 to 127); a float is rounded half to even, as `round()` of MicroPython (2.5 gives 2). `false`, and nothing changes on the air, when it does not fit. The same frame again changes nothing. |
| `bool advertise(name, value, uint8_t size = 2)` | Same with another name (25 bytes at most). |
| `bool advertise(name, text)` | A name and a text: 26 bytes of UTF-8 minus the length of the name (15 with `name()`). |
| `bool advertise()` / `advertise(name)` | The name alone. |
| `bool setInterval(uint16_t ms = 30)` | Time between two advertisements, 20 to 10240 ms. |
| `void stopAdvertising()` | Stops advertising; listening goes on. |
| `void listen(bool on = true)` | Listens in the background, or stops at the end of the running listening phase. |
| `int scan(uint32_t ms)` | Listens for `ms`, blocking; returns the number of devices heard. Empties the table first, pauses advertising and listening, then resumes them. |
| `int devices(String* out, int max, const char* prefix = "")` | Writes the names heard within `setMaxAge()` that start with `prefix`, strongest signal first, and returns how many. A device without a name is listed by its address. Pass an array of `SteamiRadio::MAX_DEVICES` (16) to get them all. |
| `bool heard(name)` | `true` when `name` (or an address) was heard within `setMaxAge()`. |
| `int rssi(name)` | Signal strength (dBm) of its last frame, `0` when silent. |
| `bool hasValue(name)` / `int value(name)` | Whether its last frame carries an integer, and that integer (`0` otherwise). |
| `bool hasText(name)` / `String text(name)` | Whether its last frame carries a text, and that text (`""` otherwise). |
| `bool received(name)` | `true` once per new frame of `name`, as `SteamiButtons::wasPressed()`. |
| `void setMaxAge(uint32_t ms = 3000)` | Age after which a silent board is forgotten. A message counts as a sign of life, and the time this board spends sending one does not count. |
| `void update()` | Reads the frames heard and switches between advertising and listening. `advertise()`, `listen()`, `scan()`, `devices()`, `heard()`, `rssi()`, `hasValue()`, `value()`, `hasText()`, `text()` and `received()` call it first; `begin()`, `name()`, `setInterval()`, `stopAdvertising()`, `setMaxAge()` and `end()` do not. |
| `void end()` | Stops advertising and listening and forgets the devices. The radio stays started. |

* **Alternation.** The BLE HCI Layer stack refuses to advertise during a scan,
  and the other way round. When the sketch advertises and listens, the radio
  advertises for a random 100 to 355 ms (one interval at least), then listens
  for another random 100 to 355 ms: 0.2 to 0.7 s per cycle, so a value takes a
  few cycles at most to reach another board. Both turns are drawn at random:
  with turns of nearly the same length, two boards stay in step and miss each
  other for several seconds. While another board sends a message, the radio
  only listens (3.6 s at most), so that it misses none of its parts and answers
  after its end. Listening alone chains scans of 300 to 427 ms.
* **`update()`.** STM32duinoBLE hands over the frames heard and the radio
  switches only when the sketch calls it (`BLE.poll()`): call `update()` in
  `loop()`, at least every few milliseconds, and wait with `millis()` rather
  than a long `delay()`, during which the radio neither switches nor hears.
* **Table.** 16 devices at most: a new one replaces an unnamed one, or else
  the one heard first. An empty name field leaves a device unnamed: it is
  listed by its address. The board never hears itself. Two boards with the same
  name: `rssi()` and `value()` read the one heard last.
* **Name and address.** The name is stable; the Bluetooth address changes at
  each start: STM32duinoBLE advertises with a random static address drawn by
  `BLE.begin()`. The address only serves to ignore the board's own frames and
  to list the devices without a name, so a board without a name shows up under
  a new address after a reset.
* **One object.** `SteamiRadio` takes the `BLEDiscovered` handler and drives
  advertising and scanning: a sketch uses `SteamiRadio` or the `BLE` object,
  not both, and one `SteamiRadio`.

| MicroPython (`steami.Radio`) | Arduino (`SteamiRadio`) |
|------------------------------|-------------------------|
| `begin()`, `name()` | `begin()`, `name()` |
| `advertise(value=v)`, `advertise(name, v, size=1)` | `advertise(v)`, `advertise(name, v, 1)` |
| `advertise(name, "text")`, `advertise(name)` | `advertise(name, "text")`, `advertise(name)` |
| `set_interval(ms)`, `stop_advertising()` | `setInterval(ms)`, `stopAdvertising()` |
| `listen(on)`, `scan(ms)` | `listen(on)`, `scan(ms)` |
| `devices(prefix)` | `devices(out, max, prefix)` |
| `rssi(name)`, `None` when silent | `rssi(name)`, `heard(name)` |
| `value(name)`: int, text or `None` | `hasValue(name)` / `value(name)`, `hasText(name)` / `text(name)` |
| `received(name)`, `set_max_age(ms)`, `end()` | `received(name)`, `setMaxAge(ms)`, `end()` |
| timers in the background | `update()` in `loop()` |
| `sending()`, from a callback | none: `send()` blocks and calls nothing of the sketch |

#### Messages and groups

`SteamiRadio` also sends texts and named values, up to 128 bytes of UTF-8, as
the radio of the micro:bit does, with groups. It is the twin of the messages of
`steami.Radio` in micropython-steami-lib: the boards of the two languages read
each other. The example `RadioMessages` sends `("ping", n)` on A and prints what
it receives.

```cpp
#include <STeaMi.h>
#include <SteamiRadio.h>

SteamiRadio radio;

void setup() {
    radio.setGroup(1);                // 0 to 255, 0 by default; the radio starts listening
}

void loop() {
    radio.update();
    radio.send("hello");              // a text
    radio.sendValue("temp", 21.5);    // an int, a float or a text, with a name
    SteamiRadioMessage m;
    while (radio.receive(m)) {        // kind, name, value, sender
        Serial.println(m.sender + " " + m.name + " " + m.value);
    }
}
```

| Method | Does |
|--------|------|
| `void setGroup(uint8_t group)` | Group of the messages sent and received, 0 to 255 (0 by default); only the messages of the same group are kept. Starts listening. |
| `bool send(text)` | Sends a text of 128 bytes at most, and blocks until it is out (up to 3 s more when the air is busy). Starts listening. `false`, and nothing is sent, when it is too long or not UTF-8, or without radio. |
| `bool sendValue(name, value)` | Sends a name and an int, a float or a text; the name, a NUL byte and the value as text take 128 bytes at most; a `bool` goes as the int 0 or 1. `false` as `send()`, for `nan` and the infinities, and for an unsigned int above 2^63 - 1. |
| `bool receive(SteamiRadioMessage& m)` | Takes the oldest message heard into `m` and returns `true`, or returns `false` when there is none. The first call starts listening. |
| `void sniff(bool on = true)` | Raw listening of kit message frames from every group (marker `0x03`), without emitting (`advertise()`, `send()` and `sendValue()` do nothing and return `false`). `sniff(false)` returns to normal mode. |
| `bool receiveFrame(SteamiRadioFrame& frame)` | Takes the oldest raw kit frame heard in sniff mode into `frame` (`data`, `length`, `rssi`) and returns `true`, or `false` when there is none. Queue of 16, no deduplication. |
| `void showActivity(SteamiScreen& screen, bool on = true)` | Draws a radio icon in a band at the top of `screen` while a message goes out or comes in (off by default). The screen must outlive its use. |

`SteamiRadioMessage` has four fields: `kind` is 0 for a text (`name` is `""` and
`value` the text), 1 for an int, 2 for a float, 3 for a text with a name;
`value` is always the text of the body (`"42"`, `"3.5"`, `"ok"`: a number comes
as text, convert it with `toInt()` or `toFloat()`); `sender` is `"XXXX"`, the end
of the `name()` of the sender. `sendValue(name, 'c')` sends the number 99, as
`'c'` is an integer in C++: send `"c"` for a text.

**Listening is automatic.** `setGroup()`, `send()`, `sendValue()` and `receive()`
start listening when the radio is not listening, so a sketch needs no `listen()`
to receive or to wait for a quiet air. The exception is a sketch that called
`listen(false)`: listening then stays off until `listen()` is called again
(`end()` forgets it). A board that only sends messages therefore also listens
between two messages.
The first message after listening started by itself waits 300 ms to listen; a sketch that called `listen()` itself gets no extra wait.

**Values.** A float travels as text in `%g` (6 significant digits): `3.14159265`
arrives as `3.14159`. A boolean travels as the int 0 or 1 (`true` arrives as
`1`). `nan` and the infinities are refused when sending and dropped when
received.

The queue keeps 8 messages in arrival order: beyond, the oldest is lost. A
message heard twice (same sender and number) is kept once for 10 s. `value()`
ignores the frames of messages, and `receive()` ignores the frames of
`advertise()`: a sketch can use both.

**Durations.** A message goes out in frames of 22 bytes of body at most, each
held 200 ms and sent in 3 rounds: about 0.6 s per frame, so 0.6 s for a short
message and about 3.6 s for 128 bytes (6 frames). The icon of `showActivity()`
adds about 0.1 s per message: 0.7 s for a short one, 3.7 to 3.8 s for 128 bytes
(measured). Below 200 ms per frame nothing
gets through (measured). **A board hears nothing while it sends**: listening
stops during `send()` and resumes after. Two boards that send at the same time
do not hear each other, so `send()` first listens before talking (listening starts by itself): it waits
until no other board (any group) has sent a message frame for 300 ms, for 3 s at
most, then sends anyway. A board can therefore answer a message at once: the
answer waits for the sender to finish. Frames of `advertise()` never delay a
send.

**Frame.** A message is one manufacturer data field (AD type 0xFF), with no
name, of 7 to 28 bytes, the same as in MicroPython:

| Byte | Field |
|------|-------|
| 0 | marker `0x03` (a frame of `advertise()` never starts with it) |
| 1 | group |
| 2-3 | sender, the last two bytes of the address, little-endian |
| 4 | message number, 8 bits, random at start |
| 5 | `index << 4 \| total`, total 1 to 15, index 0 to total-1 |
| 6 | type: 0 text, 1 int, 2 float, 3 text with a name |
| 7-28 | part of the body, 22 bytes at most |

The body is the text for type 0. For types 1 to 3 it is the name, a `0x00` byte,
then the value as text. The body is cut into bytes before the UTF-8 decoding: an
accented letter can fall across two frames.

**Cost.** `SteamiRadio` brings STM32duinoBLE into the sketch. The `Radio`
example grew from 76 136 to 89 248 bytes of flash and from 7 904 to 9 476 bytes
of RAM with the messages. `RadioMessages`, with the screen, takes 128 276 bytes
of flash and 10 688 of RAM.

### Caesar and RSA

`SteamiCrypto.h` (included by `STeaMi.h`) has the Caesar and RSA blocks of the
kit's block editor as functions, with the same results as the Python helpers of
the blocks: a board running this code and a board running the blocks read each
other's messages. The example `Crypto` encrypts a sentence with a shift of 3,
generates an 8-bit key pair, encrypts `saucisse` and decrypts it.

```cpp
String secret = steamiCaesar("Hello STeaMi", 3, true);   // "Khoor VWhdPl"
String clear = steamiCaesar(secret, 3, false);

uint64_t pub[2];   // {n, e}
uint64_t priv[2];  // {n, d}
steamiRsaGenerateKeys(8, pub, priv);
String cipher = steamiRsaCipher("saucisse", pub);   // numbers separated by spaces
String back = steamiRsaDecipher(cipher, priv);      // "saucisse"
```

| Function | Does |
|----------|------|
| `String steamiCaesar(text, int shift, bool encrypt)` | Moves each ASCII letter by `shift` places (encrypt) or by `-shift` (decrypt), the case kept. Digits, punctuation, spaces and accents stay as they are: only the 26 ASCII letters move, as with `str.isalpha()` of MicroPython. The shift is taken modulo 26. |
| `bool steamiRsaGenerateKeys(uint8_t bits, uint64_t pub[2], uint64_t priv[2])` | Draws two primes of `bits` bits (8 to 32) and writes the public key `{n, e}` and the private key `{n, d}`. `false` outside 8 to 32. |
| `String steamiRsaCipher(message, const uint64_t key[2])` | The code of each character to the power of the exponent modulo `n`, in decimal, separated by a space. |
| `String steamiRsaDecipher(cipher, const uint64_t key[2])` | The message of a cipher made by `steamiRsaCipher()` or by the block. |
| `bool steamiKeyFromText(text, uint64_t key[2])` | Reads a key printed as `(n, e)`, as `key_from_text` of micropython-steami-lib. `false` for anything else. |

The keys are toy keys: the random numbers come from a simple generator, as in
the blocks, and a key of 8 to 32 bits is broken in no time. This is for learning
how RSA works, not for keeping a secret. Where the block raises an error
(a character whose code is at least `n`, a text that is not UTF-8, a number that
is not made of digits), the function gives an empty `String`, because a sketch
has no exception. A message cannot hold the character of code 0.

### Heading convention

`SteamiCompass::heading()` is in degrees clockwise from north, in [0, 360),
with the board held flat and the screen up. 0 means that the top edge of the
screen (the edge with the USB connector, which is on the back of the board)
points north, 90 east, 180 south and 270 west. It is `atan2(-x, y)` of the
corrected X and Y fields, measured on a V1c: the convention of the
`SteamiLIS2MDL` driver (`headingFlatOnly()`). Without tilt compensation, so keep
the board flat. With the screen up, the accelerometer reads `z` about -1 g.

`SteamiCompass::headingTiltCompensated()` gives the same heading for a tilted
board, up to about 60 degrees: it reads the ISM330DL accelerometer (started as
by `SteamiAccelerometer::begin()`, +-8 g at 104 Hz) and calls
`SteamiLIS2MDL::headingWithTiltCompensation()`. Flat, it equals `heading()`.
Its first call sets the ISM330DL to +-8 g at 104 Hz, as `SteamiAccelerometer`
does: it replaces a range that the sketch set on the ISM330DL before.
It needs a 3D calibration: `calibrate()`, the `cm` calibration of the board
config, or `calibrateMinmax3d()`. After `calibrateMinmax2d()` the `z` field is
not calibrated and the result is meaningless. It returns `NAN` when the compass
or the accelerometer is unavailable or a read fails. A missing accelerometer is
reported under the `SteamiAccelerometer` name (`E10`), not under
`SteamiCompass`. The sign of the LIS2MDL Z axis was measured on a V1c on
2026-11-28
([micropython-steami-lib#344](https://github.com/steamicc/micropython-steami-lib/issues/344)).

`direction()` returns the nearest of eight sectors, each 45 degrees wide and
centred on its name: `"N"`, `"NE"`, `"E"`, `"SE"`, `"S"`, `"SW"`, `"W"` or
`"NW"`.

### Messages of the function classes

| Code | Text |
|------|------|
| `E10` | `[STeaMi] SteamiTemperature: the BME280 temperature sensor (I2C 0x76) did not answer. Check the board or try another one. (E10)` |
| `E10` | `[STeaMi] SteamiTemperature: no temperature sensor answered (WSEN-HIDS, WSEN-PADS). Check the board or try another one. (E10)` |
| `E10` | `[STeaMi] SteamiAccelerometer: the ISM330DL accelerometer (I2C 0x6B) did not answer. Check the board or try another one. (E10)` |
| `E10` | `[STeaMi] SteamiCompass: the LIS2MDL compass (I2C 0x1E) did not answer. Check the board or try another one. (E10)` |
| `E10` | `[STeaMi] SteamiButtons: the MCP23009E D-PAD expander (I2C 0x20) did not answer. The A, B and MENU buttons still work. (E10)` |
| `E10` | `[STeaMi] SteamiMicrophone: the IMP34DT05 microphone (PDM, MIC_CLK PA3 / MIC_IN PA10) sent no sound. Check the board or try another one. (E10)` |
| `E11` | `[STeaMi] SteamiTemperature: this STeaMi is set as a V1c (forced by Steami.begin()), but its BME280 temperature sensor (I2C 0x76) did not answer. Check the #define, Steami.begin() or the board config. (E11)` |
| `E20` | `[STeaMi] SteamiLight: this STeaMi is a V1c, it has no light sensor (APDS-9960 is on V1a/V1b only). read() will return 0. (E20)` |
| `E20` | `[STeaMi] SteamiColor: this STeaMi is a V1c, it has no colour sensor (APDS-9960 is on V1a/V1b only). read() will return false. (E20)` |
| `E20` | `[STeaMi] SteamiGesture: this STeaMi is a V1c, it has no gesture sensor (APDS-9960 is on V1a/V1b only). read() will return NONE. (E20)` |
| `E20` | `[STeaMi] <Class>: this STeaMi is a <release>, it has no <noun> (<chip> is on <other release> only). <fallback> (E20)` |

`E10` means that the chip of the release did not answer: with one candidate the
text names the chip and its I2C address (its PDM pins for the microphone), with
several it lists them. The text of the microphone is the same as in MicroPython. `E11`
replaces it only for the sensors that differ between releases (temperature,
humidity, pressure, light, colour and gesture) when the release was forced
(`Steami.begin(...)`, `#define`) or read from the board config: the text then
tells you to check that setting. Distance, proximity, battery, accelerometer, gyroscope,
magnetometer, compass, buttons and microphone are on every release, so they
always use `E10`.
`E20` means that the function does not exist on this release. Only
`SteamiLight`, `SteamiColor` and `SteamiGesture` can print it, on a V1c (the
APDS-9960 is on V1a/V1b only); the other classes exist on every release. The
class name, the sensor and the end of the text change from one class to
another; the code and the shape do not. The classes that share a chip with
another one (the ISM330DL, the LIS2MDL, the VL53L1X, the APDS-9960) print their own message
once each.

### Calibration

When the board config holds a temperature calibration (`tc`), it is applied
automatically in `begin()`, once per chip, also when the release is forced.
The keys are the same as in the MicroPython `steami_config`:

| Key | Chip |
|-----|------|
| `bme` | BME280 |
| `hid` | WSEN-HIDS |
| `pad` | WSEN-PADS |

`printInfo()` adds `, calibrated` to the line of a chip that got its
calibration. `Steami.calibrate(chip)` applies it on demand and
`Steami.calibrated(chip)` tells whether it was applied. Without a config
zone, nothing changes.

Three more keys are applied automatically when the config holds them, with the
same names as in the MicroPython `steami_config`:

| Key | Fields | Goes to |
|-----|--------|---------|
| `ca` | `ox`, `oy`, `oz` offsets in g | the ISM330DL (accelerometer) |
| `cm` | `hx`, `hy`, `hz` hard iron in LSB, `sx`, `sy`, `sz` scales | the LIS2MDL (magnetometer and compass); `calibrate(seconds, true)` of `SteamiCompass` or `SteamiMagnetometer` writes it |
| `mi` | `o` offset in dB | the IMP34DT05 (microphone): `setLevelOffset()` of the shared driver |

The microphone calibration is applied when the driver starts, by
`SteamiMicrophone::begin()` or `steamiImp34dt05()`, before the stream starts:
the config zone takes about half a second to read through the DAPLink bridge,
longer than the 64 ms buffer of the driver, so a sketch starts with an empty
buffer and `overruns()` at 0. `Steami.calibrate(SteamiChip::IMP34DT05)`
called before returns `false` and is tried again then. `setOffset()` of a
`SteamiMicrophone` adds on top of it. `Steami.end()` sets the driver offset
back to 0. A `mi` entry without a numeric `o` is ignored. The
[`calibrate_microphone`](../steami_config/examples/calibrate_microphone/)
example of `steami_config` measures it against a sound level meter.

The classes share their driver with `Steami.bme280()` and the others: once a
class has begun, the shared driver returns calibrated temperatures, and a
`setTemperatureOffset()` or `calibrateTemperature()` that your sketch made
earlier is overwritten. Call `setTemperatureOffset(0)` on the shared driver
to read it without calibration.

## Colours

`SteamiRgb` is a colour, stored as one RGB565 word. `SteamiColor::rgb()` returns
one, and the display classes take one. Include `SteamiRgb.h` (or `SteamiColor.h`).

| Name | RGB | Grey level |
|------|-----|-----------|
| `STEAMI_BLACK` | 0, 0, 0 | 0 |
| `STEAMI_GRID_DARK` | 51, 51, 51 | 3 |
| `STEAMI_DARK` | 102, 102, 102 | 6 |
| `STEAMI_BLUE` | 85, 85, 255 | 6 |
| `STEAMI_RED` | 255, 85, 85 | 8 |
| `STEAMI_GRAY` | 153, 153, 153 | 9 |
| `STEAMI_LIGHT` | 187, 187, 187 | 11 |
| `STEAMI_GREEN` | 119, 255, 119 | 12 |
| `STEAMI_YELLOW` | 255, 255, 85 | 14 |
| `STEAMI_WHITE` | 255, 255, 255 | 15 |

```cpp
SteamiRgb orange(255, 128, 0);        // red, green, blue from 0 to 255
SteamiRgb same = {255, 128, 0};       // the braces work wherever a colour is expected
SteamiRgb mid = SteamiRgb::gray(8);   // 16 grey levels, 0 black to 15 white
uint16_t word = orange.rgb565();      // the RGB565 word
uint8_t level = orange.gray4();       // grey level 0..15, what an OLED shows
```

* An integer is not a colour: write `SteamiRgb::gray(15)`, not `15`. A grey
  level cannot turn into dark blue by mistake.
* The primitives never adjust a colour. `STEAMI_BLUE` on `STEAMI_DARK` is
  invisible on the OLED, where both are grey level 6.

## Display

`SteamiDisplay` draws on the screen of the board, V1a/V1b or V1c, with the
same calls. Include `SteamiDisplay.h` (or `STeaMi.h`), call `begin()` first in
`setup()`, draw, then `show()`.

```cpp
#include <SteamiBoard.h>
#include <SteamiDisplay.h>

SteamiDisplay screen;

void setup() {
    screen.begin();                       // first in setup(), never from a global initialiser
}

void loop() {
    screen.clear();
    screen.circle(screen.centerX(), screen.centerY(), 30, STEAMI_GREEN);
    screen.text("Hello", 40, 60, STEAMI_WHITE);
    screen.show();                        // nothing reaches the panel before this
    delay(1000);
}
```

| | V1a / V1b | V1c |
|-|-----------|-----|
| Panel | SSD1327, 128x128, 16 greys | GC9A01, 240x240, RGB565 |
| Frame buffer | 8 192 B, allocated when the screen is first used | 115 200 B, allocated by `begin()` |
| `show()` | 10 to 15 ms | at least 57.6 ms |

All coordinates are physical pixels of the panel: origin top-left, `x` to the
right, `y` down. On the OLED a colour becomes its grey level.

| Method | Description |
|--------|-------------|
| `explicit constexpr SteamiDisplay(SteamiBoard& board = Steami)` | Stores the address of the board only; touches no hardware. |
| `bool begin()` | Begin the screen once and keep the result. `false` with one message (`E30`, `E31`). Idempotent. |
| `bool isAvailable() const` | True once the screen began. |
| `SteamiStatus status() const` | `OK`, `NOT_STARTED`, `UNKNOWN_BOARD` or `NO_MEMORY`. |
| `const char* error() const` | `""` when `OK`, else `"not started"`, `"unknown board"` or `"no memory"`. |
| `bool isColor()` | True on a V1c. |
| `int16_t width()` / `int16_t height()` | Size of the panel: 128 or 240. |
| `int16_t centerX()` / `int16_t centerY()` | Centre of the panel. |
| `int16_t radius()` | Half the width. |
| `void clear(SteamiRgb c = STEAMI_BLACK)` | Fill the screen. |
| `void pixel(int16_t x, int16_t y, SteamiRgb c = STEAMI_WHITE)` | One pixel. |
| `void line(int16_t x1, int16_t y1, int16_t x2, int16_t y2, SteamiRgb c = STEAMI_WHITE)` | A line, ends included. |
| `void hline(int16_t x, int16_t y, int16_t w, SteamiRgb c = STEAMI_WHITE)` | A horizontal line of `w` pixels. |
| `void vline(int16_t x, int16_t y, int16_t h, SteamiRgb c = STEAMI_WHITE)` | A vertical line of `h` pixels. |
| `void rect(int16_t x, int16_t y, int16_t w, int16_t h, SteamiRgb c = STEAMI_WHITE, bool fill = false)` | A rectangle, outline or filled. |
| `void circle(int16_t cx, int16_t cy, int16_t r, SteamiRgb c = STEAMI_WHITE, bool fill = false)` | A circle, outline or filled. |
| `void triangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, SteamiRgb c = STEAMI_WHITE, bool fill = false)` | A triangle, outline or filled. |
| `void arc(int16_t cx, int16_t cy, int16_t r, int16_t startDeg, int16_t sweepDeg, SteamiRgb c = STEAMI_WHITE, uint8_t width = 1)` | A ring segment. Degrees, 0 = noon, clockwise; `r` is the outer radius and the ring is `width` thick inward. |
| `void text(const char* s, int16_t x, int16_t y, SteamiRgb c = STEAMI_WHITE, uint8_t scale = 1)` | Text in 8x8 glyphs on the 128 px screen, Spleen 8x16 on the 240 px screen, `scale` times larger; the same width on both (`CHAR_W`, 8 px per glyph at scale 1), height `textHeight(scale)` (`CHAR_H`, 8, is the glyph height on the 128 px screen only). UTF-8: `°` is drawn; accents are drawn on the 240 px screen and folded to their plain letter on the 128 px screen. |
| `int16_t textWidth(const char* s, uint8_t scale = 1) const` | Width in pixels; counts glyphs, not bytes. |
| `int16_t textHeight(uint8_t scale = 1)` | Line height in pixels: 8 per scale on 128, 16 on 240. |
| `void show()` | Send the drawing to the panel. |
| `void showRows(int16_t y, int16_t h)` | Send only the rows `y` to `y + h - 1`, in about `h / height()` of the time of `show()`. For a game or an animation: draw again what moved, then send its rows. |
| `void rotate(bool upsideDown)` | Turn the picture by 180 degrees. |
| `void invert(bool on)` | Invert the panel. |
| `void powerOn()` / `void powerOff()` | Switch the panel on or off. |
| `SteamiDisplayBackend* backend()` | The backend of the board, built but not begun; `nullptr` without one. Its `pixelAt(x, y)` reads back what the screen shows, in RGB565 (a grey level of the OLED as `SteamiRgb::gray(level)`), for screen captures. |

Since this release, `text()` is 16 px tall at scale 1 on the V1c, and stacked lines use `textHeight()`.

Rules:

* Everything is clipped to the panel: a shape that goes off the edge is cut,
  never wrapped.
* The first drawing call begins the screen if your sketch did not.
* After a failure nothing is drawn and `show()` does nothing; `error()` says
  why.
* Every `SteamiDisplay` shares the one screen of the board.
* The geometry (`width()`, `height()`, ...) is valid before `begin()`. On a
  V1a/V1b this already allocates the 8 KB buffer.
* Use it from `setup()` onwards only, never from a global initialiser: it
  detects the release over I2C before the core is initialised.
* V1a/V1b never report `E31`.
* To avoid the detection, force the release before the first drawing call
  (`Steami.begin(SteamiRelease::V1C)` or `#define STEAMI_BOARD_V1C`).
* Checked on a V1c; V1a/V1b only by the native tests.

Messages of the display (`who` is `SteamiDisplay`):

| Code | Text | `error()` |
|------|------|-----------|
| `E30` | `[STeaMi] SteamiDisplay: cannot tell if this board is a V1a/V1b or a V1c. Add #define STEAMI_BOARD_V1C (or V1B) before #include <STeaMi.h>. (E30)` | `"unknown board"` |
| `E31` | `[STeaMi] SteamiDisplay: not enough RAM for the colour screen (115200 bytes in one block). Call screen.begin() first in setup(). (E31)` | `"no memory"` |

## Screen

`SteamiScreen` is a `SteamiDisplay` (everything above works on it) that adds
widgets placed for the round screen, on both panels. Include `SteamiScreen.h`
(or `STeaMi.h`) and call `begin()` first in `setup()`.

```cpp
#include <Arduino.h>
#include <SteamiScreen.h>
#include <SteamiTemperature.h>

SteamiScreen screen;
SteamiTemperature temperature;

void setup() {
    Serial.begin(115200);  // the screen and the sensor report their errors here
    screen.begin();
    temperature.begin();
}

void loop() {
    screen.clear();
    screen.title("Temperature");
    screen.value(temperature.read(), "°C");
    screen.subtitle(temperature.chip());  // "WSEN-HIDS" on V1a/V1b, "BME280" on V1c
    screen.show();
    delay(500);
}
```

Immediate mode, as in MicroPython: `clear()`, the widgets in call order (a later
widget paints over an earlier one), then `show()`.

| Method | Default colour | Description |
|--------|----------------|-------------|
| `explicit constexpr SteamiScreen(SteamiBoard& board = Steami)` | | Same as `SteamiDisplay`; touches no hardware. |
| `void title(const char* text, SteamiRgb c = STEAMI_GRAY)` | `STEAMI_GRAY` | One line at the top. |
| `void subtitle(const char* l1, const char* l2 = nullptr, const char* l3 = nullptr, SteamiRgb c = STEAMI_DARK)` | `STEAMI_DARK` | One to three lines at the bottom (3 lines at most). |
| `void subtitle(const char* l1, SteamiRgb c)` | | One line, with a colour. |
| `void subtitle(const char* l1, const char* l2, SteamiRgb c)` | | Two lines, with a colour. |
| `void scroll(const char* s, uint16_t delayMs = 80, SteamiRgb c = STEAMI_WHITE)`, `void scroll(const char* s, SteamiRgb c)` and the same with a `String` | `STEAMI_WHITE` | One line scrolling from right to left across the middle of the screen, like the micro:bit's `display.scroll()`; returns once the last character has left. See [Scrolling text](#scrolling-text). |
| `void value(SteamiValue v, const char* unit = nullptr, SteamiAt at = SteamiAt::CENTER, const char* label = nullptr, SteamiRgb c = STEAMI_WHITE, uint8_t scale = 2, int16_t yOffset = 0)` | `STEAMI_WHITE` | A number or a text in large digits, with its unit (`STEAMI_LIGHT`) and its label (`STEAMI_GRAY`). At `scale` 2 a digit is 16 px wide on the 128 px screen and 24 px on the 240 px screen, smaller when the value does not fit. |
| `void value(SteamiValue v, const char* unit, SteamiRgb c)` | | The value at the centre, with a colour. |
| `void setDecimals(uint8_t d)` | | Digits after the point for float values: 1 by default, 4 at most. Per object. |
| `void bar(float v, float maxV = 100, int16_t yOffset = 0, SteamiRgb c = STEAMI_LIGHT)` | `STEAMI_LIGHT` | A horizontal bar filled from 0 to `maxV`. |
| `void bar(float v, float maxV, SteamiRgb c)` | | The bar at the centre, with a colour. |
| `void text(const char* s, SteamiAt at = SteamiAt::CENTER, SteamiRgb c = STEAMI_WHITE, uint8_t scale = 1)` | `STEAMI_WHITE` | Text at a position; `text(s, x, y, ...)` of `SteamiDisplay` is still there, in pixels. |
| `uint8_t maxChars()` | | Characters of scale 1 across the panel: 16 on 128, 30 on 240. |
| `int32_t u(int32_t v128)` | | A length in 128-px units on this panel: `v * width() / 128`, truncated toward zero (`u(10)` is 10 on 128, 18 on 240). Twin of MicroPython's `screen.u()`. |
| `void gauge(float v, float minV = 0, float maxV = 100, SteamiRgb c = STEAMI_LIGHT, uint8_t arcWidth = 0)` | track `STEAMI_DARK`, labels `STEAMI_GRAY`, fill `STEAMI_LIGHT` | A ring of 270 degrees near the edge, gap at the bottom, filled clockwise from the lower left; the integer parts of `minV` and `maxV` sit inside its two ends. No value: draw it with `value()`. |
| `template <size_t N> void graph(const SteamiHistory<N>& h, float minV = 0, float maxV = 100, SteamiRgb c = STEAMI_LIGHT)` and `void graph(const float* data, size_t n, float minV = 0, float maxV = 100, SteamiRgb c = STEAMI_LIGHT)` | axes and labels `STEAMI_DARK`, dashed middle line `STEAMI_GRID_DARK`, newest value `STEAMI_WHITE`, curve `STEAMI_LIGHT` | A curve of the last values, oldest on the left, between the min and max labels, with a dashed middle line; the integer part of the newest value is written above the box (`--` when there is none or it is `NAN`). |
| `template <size_t N> int menu(const char* const (&items)[N], int selected = 0, SteamiRgb c = STEAMI_WHITE)` and `int menu(const char* const* items, size_t n, int selected = 0, SteamiRgb c = STEAMI_WHITE)` | bar `STEAMI_DARK`, selected `STEAMI_WHITE`, others `STEAMI_GRAY` | A list of items with the selected one marked; returns the selected index, wrapped into the list. |
| `void compass(float headingDeg, SteamiRgb c = STEAMI_LIGHT)` | rose `STEAMI_DARK`, N `STEAMI_WHITE`, E S W `STEAMI_GRAY`, needle `c` | A compass rose whose needle points to real north. |
| `void watch(uint8_t h, uint8_t m, uint8_t s = 0, SteamiRgb c = STEAMI_LIGHT)` | dial `STEAMI_DARK`, 12 3 6 9 `STEAMI_WHITE`, seconds and pivot `STEAMI_GRAY`, hour and minute hands `c` | An analog watch. |
| `void face(SteamiFace f, bool compact = false, SteamiRgb c = SteamiRgb(255, 255, 0))` | yellow of the idle eyes, 255, 255, 0 (grey level 14) | A face, centred, in the style of the idle eyes. |
| `void face(SteamiFace f, SteamiRgb c)` | | The same, with a colour. |
| `void face(const uint8_t bitmap[8], bool compact = false, SteamiRgb c = SteamiRgb(255, 255, 0))` | yellow of the idle eyes | Your own 8x8 face. |

`SteamiFace` names the sixteen faces:

- faces: `HAPPY`, `SAD`, `SURPRISED`, `SLEEPING`, `ANGRY`, `LOVE` (heart eyes),
  `NEUTRAL`, `WINK`, `JOY`, `SILLY`, `CONFUSED`, `COOL`, `SKULL`;
- signs: `HEART`, `YES` (a check mark), `NO` (a cross).

They light the same pixels as in MicroPython. `compact` draws them at 8/11 of the
size and a little higher, to leave room for a title and a subtitle. The holes of
`SKULL` are drawn in black, so it needs a black background; the other faces only
draw their own pixels.

`face(bitmap)` takes your own picture: 8 bytes, one per row from top to bottom,
the leftmost pixel in the high bit (`0x80`); `nullptr` draws nothing. It is drawn
as squares of 11 px on the 128 px screen, 8 px when `compact`.

#### Scrolling text

```cpp
screen.scroll("Hello STeaMi, this text scrolls");
screen.scroll("Faster, in green", 30, SteamiRgb(0, 255, 0));
```

`scroll(s, delayMs = 80, c = STEAMI_WHITE)` scrolls one line of text from right
to left across the middle of the screen, like the micro:bit's `display.scroll()`.
It blocks until the last character has left the screen. The text moves 2 px per
frame on both panels, and each frame is followed by a pause of `delayMs` ms,
except the last one: `scroll()` returns as soon as the last frame is shown. A
text of `n` characters takes `ceil((width() + 8 n) / 2)` frames.

* The line is drawn like `text(s, x, y)` at scale 1 (8x8 font on 128 px,
  Spleen 8x16 on 240 px), on the rows of the vertical middle, where the round
  screen is widest.
* `c` defaults to white, the colour of `text()`.
* The band of the line (8 rows on 128 px, 16 on 240 px) is cleared to black at
  each frame and left black when `scroll()` returns: what was drawn in the
  middle band is erased, so `scroll()` is meant for a black background. The rest
  of the screen stays as it was.
* Each frame sends only the rows of the band to the panel, so the speed follows
  `delayMs`, not the time of a full `show()`. Call `show()` yourself first if
  the rest of the screen must be visible.
* `nullptr` and an empty text draw nothing and return at once.

`SteamiHistory<N>` (in `SteamiHistory.h`) keeps the last `N` values for `graph()`:
`add(v)`, `size()`, `capacity()`, `operator[](i)` (0 is the oldest; `NAN` past
`size()`), `last()` (`NAN` when empty) and `clear()`. It takes 4N + 4 bytes, no
heap, with `N` from 1 to 65535. Draw it with `screen.graph(history, min, max)`.

`SteamiAt` names the nine positions: `N`, `NE`, `E`, `SE`, `S`, `SW`, `W`, `NW`
and `CENTER` (as `"N"` ... `"CENTER"` in MicroPython).

`SteamiValue` is what `value()` shows. It accepts `int`, `unsigned`, `long`,
`unsigned long`, `float`, `double` and `const char*`; `uint8_t`, `int16_t`,
`uint16_t` and `bool` become `int`, and `0` is the number 0, not a text. A
`long long` is a compile error. A float is rounded to `setDecimals()` digits.
`NAN`, `INF`, a float beyond 999999999 and a `nullptr` text show `--`. `format()`
is the formatter `value()` uses, in `SteamiValue.h`.

Layout rules:

* The same sketch runs on 128 and 240 px: positions and `yOffset` are in the
  units of the 128 px screen, also on 240 (an offset of 8 moves the value by
  15 px there), and text on 240 uses fonts drawn for that panel (8 px per
  character, 16 px tall), for widgets and `text()` alike.
* Text never leaves the circle: it is cut (no ellipsis), or `value()` drops to
  a smaller size first.
* A title of up to 11 characters stays at the top; the examples keep to that.
* The values at `W` and `E` share one size, so two values side by side always
  match.
* A bar fill or a gauge fill is lifted to at least 4 grey levels above its
  track on the V1a/V1b grey screen (`STEAMI_BLUE` over the `STEAMI_DARK` gauge
  track becomes grey 10; the bar's track is `STEAMI_GRID_DARK`). The primitives
  of `SteamiDisplay` never adjust a colour.
* `gauge()` draws the ring and the min/max labels only: call `value()` after it
  to show the number (as in MicroPython). Its `arcWidth` is in pixels of the
  panel, not in 128 px units; 0 keeps the default.
* The needle of `compass()` points to real north and the rose turns, so the
  letters stay upright (see [Heading convention](#heading-convention)): at
  heading 90 the N is on the left. `NAN` (no sensor) draws the rose without a
  needle.
* `graph()` writes the newest value above the box itself: do not add a `value()`
  over it. It writes only two axis labels (min and max), in full inside the box;
  a `NAN` leaves a gap in the curve; values outside the range stay on the edge.
* `menu()` shows 5 rows on 128 px and 6 on 240 px; the bar follows the circle;
  `-1` wraps to the last item, and the index is returned. Keep it in an `int`:
  with a `const char* const` array, a `long`, `unsigned` or `size_t` index calls
  the `(items, n)` form, with `n` set to the index; with a `const char*` array a
  `size_t` index does too (and `unsigned` on the STeaMi, where `size_t` is
  `unsigned int`), with GCC's "ISO C++ says that these are ambiguous" warning.
* The selected text of `menu()` is lifted on the grey screen, as the fills are.
* `watch()` takes hours 0 to 23 and minutes and seconds 0 to 59; the hands move
  in whole degrees (the hour hand with the minutes, the minute hand with the
  seconds).

| MicroPython | Arduino |
|-------------|---------|
| `screen = Screen(display)` | `SteamiScreen screen;` then `screen.begin();` first in `setup()` |
| `screen.value(v, unit="C", at="W", label="TEMP", color=C)` | `screen.value(v, "°C", SteamiAt::W, "TEMP", C)` |
| `screen.subtitle("a", "b", color=C)` | `screen.subtitle("a", "b", C)` (3 lines at most) |
| `screen.bar(v, max_val=100, color=C)` | `screen.bar(v, 100, C)` |
| `screen.text("x", at="NE", scale=2)` | `screen.text("x", SteamiAt::NE, STEAMI_WHITE, 2)` |
| `screen.gauge(v, min_val, max_val, color=C)` | `screen.gauge(v, min, max, C)` |
| `screen.graph(data, min_val, max_val)` | `screen.graph(history, min, max)` with `SteamiHistory<N>` |
| `screen.scroll("text", delay_ms=30, color=C)` | `screen.scroll("text", 30, C)` |
| `screen.menu(items, selected=i)` | `i = screen.menu(ITEMS, i);` (array size deduced, index wrapped) |
| `screen.face("happy", color=C)` | `screen.face(SteamiFace::HAPPY, C)` |
| `"N"` `"NE"` ... `"CENTER"`, `BLACK` ... `YELLOW` | `SteamiAt::N` ... `SteamiAt::CENTER`, `STEAMI_BLACK` ... `STEAMI_YELLOW` |
| `screen.center`, `screen.radius`, `screen.width` | `centerX()`, `centerY()`, `radius()`, `width()` |

Examples, each reproducing a
[mockup](https://github.com/steamicc/micropython-steami-lib/tree/main/tests/mockups)
shared with `steami_screen` of MicroPython:

| Example | Mockup |
|---------|--------|
| `ScreenScroll` | no mockup: a long text scrolling across the middle, then another one in green and faster |
| `ScreenTemperature` | `01_temperature.png`: title, value with its unit, sensor name |
| `ScreenBattery` | `02_battery.png`: charge in percent, green bar, voltage and gauge name |
| `ScreenComfort` | `03_comfort_dual.png`: temperature and humidity side by side, comfort verdict |
| `ScreenGauge` | `04_circular_gauge.png`: distance of the VL53L1X in a ring |
| `ScreenCompass` | `07_compass.png`: the rose turns with the compass heading |
| `ScreenGraph` | `05_scrolling_graph.png`: light, or pressure on the V1c, over the last 20 s |
| `ScreenMenu` | `06_dpad_menu.png`: six items, UP and DOWN |
| `ScreenFaces` | `08_smiley_*.png`: the faces, one per second, full size then compact |
| `ScreenWatch` | `09_watch.png`: an analog watch |

Messages of the screen are those of the display, with `who` = `SteamiScreen`:

| Code | Text | `error()` |
|------|------|-----------|
| `E30` | `[STeaMi] SteamiScreen: cannot tell if this board is a V1a/V1b or a V1c. Add #define STEAMI_BOARD_V1C (or V1B) before #include <STeaMi.h>. (E30)` | `"unknown board"` |
| `E31` | `[STeaMi] SteamiScreen: not enough RAM for the colour screen (115200 bytes in one block). Call screen.begin() first in setup(). (E31)` | `"no memory"` |

## Using your own drivers

Some drivers are not shared by `Steami` yet. Build them on the board's bus
(the DAPLink bridge is also shared, through `Steami.daplinkBridge()`):

```cpp
#include <SteamiBoard.h>
#include <SteamiDaplinkBridge.h>

SteamiDaplinkBridge bridge(Steami.wire());

void setup() {
    Steami.begin();
    bridge.begin();
}
```

* Pass `Steami.wire()` to every driver you build yourself. It can be called
  from a global initialiser (`SteamiBME280 bme(Steami.wire());`): the bus
  object is built and begun on first use. Checked on a V1c with STM32duino
  3.1.0.
* The internal bus runs at 100 kHz. `Steami.wire().setClock(400000)` makes the
  reads faster, but on a board without a battery more of them fail: the battery
  gauge starts again about twice a second and can cut a transfer. At 100 kHz a
  read can still fail, but rarely. Do not go to 1 MHz: the APDS-9960 of the V1a
  and V1b does not work at that speed.
* Do not build a `SteamiGC9A01` or a `SteamiSSD1327` next to `SteamiDisplay`:
  that is a second frame buffer (115 200 B on a V1c, 8 KB on a V1a/V1b) and two
  drivers drawing to the same panel. The screen shows whichever called `show()`
  last.
* Never create a second `TwoWire` on `I2C_INT_SDA` / `I2C_INT_SCL`. On
  STM32duino 3.1.0 the last `TwoWire` to call `begin()` owns the I2C1
  interrupt (`i2c_handles[I2C1_INDEX]` in `twi.c`); the transfers of the other
  one time out without any error.

## Limitations

* `SteamiMicrophone` brings the `STeaMi IMP34DT05` driver, whose
  `DMA1_Channel1_IRQHandler()` is already in every sketch built from the
  `STeaMi` Library Manager package: a sketch that defines its own handler
  adds `-DSTEAMI_IMP34DT05_NO_DMA_IRQ_HANDLER`, as the
  [IMP34DT05 README](../im34dt05/README.md#limitations) explains.

## Third-party fonts

The 8x8 font of the 128 px screen is MicroPython's `extmod/font_petme128_8x8.h`
(commit b0a1b60a9b425cdb24e36d71974e902338ffb059), under the MIT license:

```text
This file is part of the MicroPython project, http://micropython.org/

The MIT License (MIT)

Copyright (c) 2013, 2014 Damien P. George

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

The fonts of the 240 px screen are generated from Spleen 2.1.0
(<https://github.com/fcambus/spleen>), under the BSD-2-Clause license:

```text
Copyright (c) 2018-2024, Frederic Cambus
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

  * Redistributions of source code must retain the above copyright
    notice, this list of conditions and the following disclaimer.

  * Redistributions in binary form must reproduce the above copyright
    notice, this list of conditions and the following disclaimer in the
    documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS
BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.
```

## Testing

```bash
make test-native/steami_board   # detection, routing, messages, lazy slots
make test-native/steami_boot    # boot idle eyes (GC9A01, SSD1327, opt-out)
make test-native/steami_microphone   # SteamiMicrophone over a simulated SAI1
make test-native/steami_display_board   # display primitives, E30, E31
make test-native/steami_screen   # widgets, layout rules, SteamiValue, E30, E31
make test-native/steami_screen_mockups   # mockups 01 to 09 at 128 and 240 px
# compare the renders with the mockups (needs Pillow and NumPy); --record accepts new scores
mkdir -p /tmp/mockups   # writePpm does not create the folder
STEAMI_PPM_DIR=/tmp/mockups .venv/bin/pio test -e native -f native/test_steami_screen_mockups
python3 scripts/mockup-review.py --ppm-dir /tmp/mockups --out /tmp/mockup-review
.venv/bin/pio test -e native_asan
.venv/bin/python3 scripts/check-footprint.py
make test-examples/steami_board
make build
make lint
```

The hardware suites run on every release and change a few checks with it
(the V1c-only checks are ignored on a V1a or V1b). Keep the board still and
flat, screen up, away from magnets, and leave the buttons alone:

```bash
make test-hardware/steami_board       # detection, logger, factory revision
make test-hardware/steami_functions   # temperature, humidity, pressure, distance, battery
make test-hardware/steami_motion      # motion, light, colour, gesture, buttons
```

`test_steami_board` writes the DAPLink config zone only on a V1c found by
probing whose config has no revision yet, and writes the saved zone back
before any assertion.

## References

* STeaMi wiki: [Board revisions](https://wiki.steami.cc/docs/hardware/revisions).
* MicroPython layer: [`steami`](https://github.com/steamicc/micropython-steami-lib/tree/main/lib/steami) (function classes) and [`steami_screen`](https://github.com/steamicc/micropython-steami-lib/tree/main/lib/steami_screen) (screen widgets).

## License

GPL-3.0-or-later — see [LICENSE](../../LICENSE).
