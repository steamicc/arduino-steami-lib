# Testing

## Overview

This repository uses PlatformIO's Unity testing framework to validate Arduino
drivers for the STeaMi board through three complementary test tiers:

* **Native tests (`tests/native/`)**
  Run on the host machine using mocks. Fast, deterministic desktop tests for
  driver logic.

* **Hardware unit tests (`tests/hardware/`)**
  Run directly on a connected STeaMi board to validate atomic driver contracts
  on real silicon.

* **Integration tests (`tests/integration/`)**
  Run on a connected STeaMi board over longer acquisition scenarios to validate
  runtime behaviour over time.

This layered strategy provides:

* fast logic validation without hardware,
* direct on-board contract validation,
* end-to-end behavioural confidence under realistic usage.

---

## Test Structure

```text
tests/
├── native/
│   └── test_<driver>/
│       └── test_main.cpp
├── hardware/
│   └── test_<driver>/
│       └── test_main.cpp
├── integration/
│   └── test_<driver>/
│       └── test_main.cpp
├── shared/
│   └── driver_checks.h
└── TESTING.md
```

Rules:

* Each suite lives inside a folder named `test_<driver>`.
* Each suite contains a `test_main.cpp`.
* All tests use the Unity framework.
* Native, hardware, and integration suites for the same driver should reuse the
  same driver name.

---

## Running Tests

The Makefile generates one phony target per suite under each tier (via
`foreach + eval`, same shape as `flash-<driver>/<example>`). The convention
is `verb/<target>` whenever there's a sub-path: tab-completion on zsh/bash
works for `make test-<tier>/<TAB>` and adding a new suite directory picks
up automatically — no Makefile edits. `make list-tests` prints every
discoverable test target across the three tiers plus the composite.

### Native tests (desktop, mock-based)

```bash
make test-native              # all native suites
make test-native/wsen_hids       # one suite — auto-discovered from tests/native/test_wsen_hids/
make test-native/led
make test-native/wire
make test-native-asan         # all of them under AddressSanitizer and UndefinedBehaviorSanitizer
```

No hardware required. CI-friendly.

### Jacdac catalogue

`make test-native/jacdac_catalogue` checks the Jacdac drivers against the
Jacdac catalogue of [microsoft/jacdac](https://github.com/microsoft/jacdac):
service classes, addresses of registers, commands and events, formats of the
readings and of what is written, product identifiers. A fake module is built
from the catalogue alone, and the class of the library must read or drive it.
`make test-tooling` checks the rest: every service class and product
identifier written in `lib/jacdac/src` is one of the catalogue.

Both read [`vectors/jacdac_catalogue.json`](vectors/jacdac_catalogue.json), the
part of the catalogue the drivers use (CC-BY-4.0). It is a copy of
`tests/golden/jacdac_catalogue.json` of micropython-steami-lib, which pins it
(`scripts/jacdac_catalogue.py` there) and runs the same checks on the
MicroPython drivers: the two libraries follow one reference. It is never
edited here. After a new copy, rewrite the header of the native suite:

```bash
python3 scripts/jacdac_catalogue_header.py
```

The service classes made of one single-value reading and the names table of
`printDevices()` are generated from the excerpt, between two marker comments in
the sources, with the choices of `scripts/jacdac_modules.json` (class, file,
scale, documentation, names). After a change of either file:

```bash
python3 scripts/jacdac_services.py
```

`make test-tooling` fails on a stale or edited block. A new service class or
product identifier goes to micropython-steami-lib first. Once the new excerpt is
copied here, `python3 scripts/jacdac_services.py --new PhSensor --product
931094303` starts the driver of a new sensor with one reading, and lists what
remains to be done by hand.
Where a driver differs from the catalogue on purpose (percent, centimetres, the
axes of the accelerometer), the difference is written in the test that needs
it, with its reason.

### Cases shared with micropython-steami-lib

`make test-native/driver_vectors` and `make test-codal` run the cases of
[`vectors/apds9960.json`](vectors/apds9960.json),
[`vectors/bme280.json`](vectors/bme280.json),
[`vectors/bq27441.json`](vectors/bq27441.json),
[`vectors/ism330dl.json`](vectors/ism330dl.json),
[`vectors/lis2mdl.json`](vectors/lis2mdl.json),
[`vectors/mcp23009e.json`](vectors/mcp23009e.json),
[`vectors/vl53l1x.json`](vectors/vl53l1x.json),
[`vectors/wsen_hids.json`](vectors/wsen_hids.json) and
[`vectors/wsen_pads.json`](vectors/wsen_pads.json) on the drivers: registers of the
chip, calls, values expected, registers left at the end. The mock tests of
micropython-steami-lib run the same files on the MicroPython drivers, so a
difference between the libraries makes a test fail. The format is described in the
[`README` of its `tests/vectors`](https://github.com/steamicc/micropython-steami-lib/blob/main/tests/vectors/README.md).

The files are copies: change them in micropython-steami-lib first. After a new copy,
rewrite the headers of the suites (`make test-tooling` fails on a stale one):

```bash
python3 scripts/driver_vectors.py
```

A case with `differs` for `cpp` is a known difference, followed by an issue: it is
reported as ignored, and fails once the difference is gone. To add a driver, copy
its file, add it to `DRIVERS` in the script, write its calls as in
`shared/wsen_hids_calls.h`, and add it to the two suites `test_driver_vectors`.

### Copies of the shared vectors

The JSON files of `vectors/` are copies of those of micropython-steami-lib. Every
day, `shared-vectors.yml` compares them and opens an issue when they differ. To
do it by hand, with a clone of micropython-steami-lib:

```bash
scripts/check-shared-vectors.sh ../micropython-steami-lib
```

### Simulator target (host-side)

```bash
make sim
```

Builds the library as a sketch does, but for neither the STM32 nor `UNIT_TEST`, links it with the
program of `tests/sim/` and runs it. It proves that the code tied to the board stays behind
`SteamiPlatform.h` and the source of the microphone behind `SteamiPdmSource.h`: a driver that reads
a register directly breaks it. It is not a simulator: only the microphone hears something, a tone.

### Hardware unit tests (real board)

```bash
make test-hardware            # all hardware suites
make test-hardware/wsen_hids     # one suite — auto-discovered from tests/hardware/test_wsen_hids/
make test-hardware/led
```

Requires a connected STeaMi over CMSIS-DAP. If no board is detected the recipe
prints `STeaMi not detected — skipping hardware tests.` and exits 0, so a CI
script that calls these without a board attached doesn't fail.

The suites of a chip that only some releases carry are ignored on the other
releases (see [Board release of a suite](#board-release-of-a-suite)), so
`make test-hardware` runs on a V1c as well as on a V1a or V1b.

### Integration tests (real board, longer scenarios)

```bash
make test-integration         # all integration suites
make test-integration/wsen_hids  # one suite — auto-discovered from tests/integration/test_wsen_hids/
```

Requires a board (same skip behaviour as hardware unit tests). Integration
suites are intentionally slower than hardware unit tests because they observe
repeated measurements over time — typically tens of seconds per suite.

### Example validation

Arduino examples are compiled as an additional hardware-free validation step.

Unlike native, hardware, and integration suites, example validation does not
use Unity and does not execute the sketch. It verifies that each example
remains valid C++ and compatible with the current driver API.

Examples are discovered automatically from:

```bash
lib/<driver>/examples/<example>/<example>.ino
```
List all available example validation targets:

```bash
make list-test-examples
```

Compile all examples:

```bash
make test-examples
```
Compile all examples for one driver:

```bash
make test-examples/wsen-hids
```
Compile one example:

```bash
make test-example/wsen-hids/DewPointMonitor
```

Aggregate example validation continues after individual build failures and
prints a final PASS/FAIL summary.

Failed builds always show their PlatformIO output. To display the full
PlatformIO output for every example, use:

```bash
make test-examples VERBOSE=1
make test-examples/wsen-hids VERBOSE=1
make test-example/wsen-hids/DewPointMonitor VERBOSE=1
```

Example validation requires no connected STeaMi board and runs as part of make ci.

### Composite per-suite target

`make test/<suite>` chains whichever tiers exist for that suite:

```bash
make test/wsen_hids              # native + hardware-unit + integration
make test/led                 # native + hardware-unit
make test/wire                # native only
```

The placeholder is `<suite>` rather than `<driver>` because some suites
cover board features or test infrastructure (e.g. `wire`, `led`) that
don't have a corresponding driver under `lib/`.

### Direct PlatformIO invocations

For ad-hoc runs outside the Makefile:

```bash
pio test -e native
pio test -e steami                                    # hardware + integration
pio test -e steami --filter hardware/test_<driver>
pio test -e steami --filter integration/test_<driver>
```

---

## Debugging a failing on-board test

By default, `make test-hardware` and `make test-integration` (and their
`/<suite>` forms) pass the output of PlatformIO through
`scripts/unity-summary.py`. It prints the name of each suite as it starts, then
a summary short enough to paste in a pull request:

```text
PASS: 3  FAIL: 1  IGNORED: 2  (12.4s)
  FAIL tests/hardware/test_wsen_hids/test_main.cpp:42 test_who_am_i
       Expected 0xBC Was 0x00
```

* `IGNORED` counts the tests of a chip the board does not carry.
* `ERROR` counts the suites that did not build, upload or finish. Their output
  follows.
* The target fails when a test failed, on an error, or when no test ran.

### Verbose mode

To see the full Unity stream and debug messages, set `VERBOSE=1` on any
on-board test target — hardware or integration, full suite or per-driver:

```bash
make test-hardware/<suite> VERBOSE=1
make test-integration/<suite> VERBOSE=1
make test-hardware VERBOSE=1
```

This enables:

* full Unity output (`-v`)
* preservation of debug messages via the `TEST_VERBOSE` build flag
* the raw output of PlatformIO, without `scripts/unity-summary.py`

For one-off extra flags to PlatformIO test (e.g. `--without-flashing`, a
specific test case filter), pass them through `PIO_TEST_EXTRA_OPTS`:

```bash
make test-hardware/wsen_hids PIO_TEST_EXTRA_OPTS="--without-flashing"
```

### Safe debug prints (Unity-compatible)

Do **not** use `Serial.println()` inside tests.

Unity uses the serial channel for its protocol. Writing directly to it will
corrupt the output and can break test parsing.

Instead, use Unity-safe debug helpers:

```cpp
#include <unity.h>

void test_example() {
    int state = 42;

    TEST_MESSAGE("Starting test");
    TEST_MESSAGE("state: 42");

    TEST_ASSERT_EQUAL(42, state);
}
```

This will:

* print safely without breaking Unity
* be visible in `VERBOSE=1` mode
* keep normal test runs clean

---

## Test Tier Responsibilities

### 1. Native tests (`tests/native/`)

Validate pure driver logic in a deterministic host environment.

Typical responsibilities:

* register decoding,
* configuration writes,
* conversion formulas,
* API behaviour with exact mock-controlled values.

These tests should be fast, deterministic, CI-friendly, and independent from
physical hardware.

### 2. Hardware unit tests (`tests/hardware/`)

Validate atomic contracts on a real STeaMi board.

Typical responsibilities:

* `begin()` succeeds on real silicon,
* `deviceId()` matches,
* one measurement returns a plausible value,
* low-level bus communication works.

These tests answer:

> "Does this individual driver call work correctly on the board?"

They are intentionally short and fail fast.

### 3. Integration tests (`tests/integration/`)

Validate runtime behaviour across a longer scenario.

Typical responsibilities:

* repeated acquisitions over time,
* expected output data rate,
* sensor values remain plausible across multiple samples,
* outputs are not frozen or stale.

These tests answer:

> "Does this driver still behave correctly when used continuously as intended?"

Integration tests complement hardware unit tests rather than replace them.

### 4. Qualification tests (`tests/qualification/`)

Qualification tests are YAML-driven human-in-the-loop physical coherence
checks run on a real STeaMi board.

They validate a higher-level question than hardware/integration suites:

> "Does a real environmental perturbation cause the sensor reading to react
> coherently?"

Typical examples:

* breathing on a humidity sensor should increase %RH,
* warming the board should raise temperature,
* covering a light sensor should reduce luminosity.

Each qualification scenario consists of:

* a `qualify.ino` sketch streaming machine-readable measurements,
* a `qualify.yaml` file declaring interactive phases, prompts, capture
  windows, and assertions.

Run available scenarios with:

```bash
make list-qualification
make qualify-wsen-hids
```
---

## Shared Driver Checks

Common atomic assertions used by both native and hardware unit tests are
defined in:

```text
tests/shared/driver_checks.h
```

Current shared helpers:

* `check_begin()` — device initializes correctly.
* `check_who_am_i()` — identity register matches expected value.
* `check_read_plausible()` — reading falls within an expected range.

Usage pattern:

* **Native suites** use exact, mock-controlled values.
* **Hardware unit suites** use broad plausibility windows on real hardware.

This keeps the same basic driver contract validated in both environments while
allowing each tier to use assertion ranges appropriate to its execution model.

Integration tests intentionally do **not** use these helpers, because they
validate multi-step runtime behaviour rather than single-call contracts. See
`tests/integration/test_wsen_hids/` for the reference shape.

---

## Board release of a suite

Some chips are not on every STeaMi release. Their hardware and integration
suites declare the release they need and call the guard of
`tests/shared/release_checks.h` first in `setUp()`:

| Suites | Release |
| --- | --- |
| `wsen_hids`, `wsen_pads` (hardware and integration), `apds9960`, `ssd1327` | V1a or V1b |
| `bme280`, `gc9a01` | V1c |

```cpp
#include "release_checks.h"

// On a V1a or a V1b only: the V1c has a BME280 instead.
constexpr SteamiRelease kRelease = SteamiRelease::V1AB;

void setUp(void) {
    if (!ignoreTestUnlessRelease(kRelease)) {
        return;
    }
    sensor.begin();
}

void tearDown(void) {
    if (boardIsRelease(kRelease)) {
        sensor.powerOff();
    }
}
```

On another release, Unity reports each test as ignored with the reason, for
example `needs a STeaMi V1a or V1b, this board is a V1c`, and the test body
does not run. The release comes from `Steami.release()`: a `STEAMI_BOARD_V1x`
define, then the revision of the board config, then the chips probed on the
bus. Probing cannot tell a V1a from a V1b, so a board found as `V1a/V1b` runs
only the `V1AB` suites, the chips common to both, as in micropython-steami-lib
and `board_i2c`. A suite of `V1A` or of `V1B` alone runs when the board config
gives that release, or when the release is forced at build time. When the
release stays unknown, the guarded suites are ignored: force the release at
build time to run them.

```bash
PLATFORMIO_BUILD_FLAGS=-DSTEAMI_BOARD_V1B make test-hardware/wsen_hids
```

The suites that run on every release and only change a few checks with it
(`steami_board`, `steami_functions`, `steami_motion`, `board_i2c`) test
`Steami.isV1c()` or `Steami.release()` in the test itself. The lists follow the `releases` field
of the scenarios of
[micropython-steami-lib](https://github.com/steamicc/micropython-steami-lib/blob/main/tests/TESTING.md),
and `tests/native/test_release_checks/` checks the guard.

---

## Mocking Approach (Native Only)

Native tests use lightweight Arduino-compatible mocks stored in
`tests/native/helpers/`. They are automatically included by the `[env:native]`
PlatformIO environment.

### Arduino mock

`Arduino.h` provides lightweight host-side replacements for the Arduino APIs
used by drivers.

GPIO and timing support:

* `pinMode(pin, mode)` records the mode into `gpioPinMode()`,
* `digitalWrite(pin, value)` records the state into `gpioPinState()`,
* `digitalRead(pin)` returns the last recorded state,
* `millis()` returns a simulated 32-bit monotonic clock,
* `delay(ms)` advances the simulated clock,
* `attachInterrupt()` and `digitalPinToInterrupt()` provide minimal interrupt
  compatibility for native tests.

The mock also provides a minimal Arduino-compatible `String` implementation for
drivers that expose or manipulate `String` values. It supports the subset used
by the repository drivers, including:

* construction from strings, integers, and floating-point values,
* `length()` and `c_str()`,
* `substring()`,
* `endsWith()`,
* `remove()`,
* character indexing,
* string concatenation.

The mock intentionally implements only the Arduino APIs required by the native
test suites. Extend it when a driver requires additional behaviour rather than
depending on the full Arduino core.

### I2C mock (`TwoWire`)

`Wire.h` provides a minimal host-side `TwoWire` implementation, plus a single
`inline TwoWire Wire;` global so drivers typed as `TwoWire&` can be passed
either `Wire` or a locally constructed instance.

Features:

* preload a register value on a specific address:

  ```cpp
  wire.setRegister(address, reg, value);
  ```

* simulate a register read (`beginTransmission` / `write` /
  `endTransmission(false)` / `requestFrom` / `read`) backed by the preloaded
  values.
* capture every `endTransmission` that carries a register write:

  ```cpp
  const auto& writes = wire.getWrites();  // vector<WriteOp{address, reg, value}>
  wire.clearWrites();
  ```

* multi-byte reads via `requestFrom(address, quantity)` then repeated `read()`.
* registers are keyed by `(address, reg)`, so a single `TwoWire` instance can
  simulate several I2C peripherals on the same bus.
* plug a behavioural model in place of the register map for peripherals that
  speak a command protocol. The model derives from `I2CDevice` and receives
  each write transaction (`onWrite(frame)`) and each read (`onRead(quantity)`):

  ```cpp
  FakeDaplinkBridge firmware;          // tests/shared/FakeDaplinkBridge.h
  Wire.attachDevice(DAPLINK_BRIDGE_DEFAULT_ADDR, &firmware);
  ```

  `FakeDaplinkBridge` reproduces the DAPLink F103 firmware: fixed 32-byte
  `WRITE_CONFIG` frames, `READ_CONFIG` blocks of 256 bytes, and reads that
  restart from the first byte of the bridge TX buffer.

The contract is pinned by the `tests/native/test_wire/` suite; see it for the
expected invocation sequence.

---

## Example: native test using the Wire mock

```cpp
#include <unity.h>

#include "Wire.h"
#include "MyDriver.h"  // accepts TwoWire& in its constructor

TwoWire wire;
MyDriver drv(wire);

void setUp(void) {
    wire = TwoWire();
    drv = MyDriver(wire);
}

void test_begin_checks_who_am_i(void) {
    wire.setRegister(MyDriver::ADDRESS, MyDriver::REG_WHO_AM_I, 0xBC);
    TEST_ASSERT_TRUE(drv.begin());
}
```

---

## Writing tests for a new driver

When adding a new driver, the expected progression is:

### Native tier

Validate configuration logic, register reads/writes, conversion helpers. Use
`driver_checks.h` for the common contract checks where they apply.

### Hardware unit tier

Validate board connectivity, identity register, one plausible measurement. Use
the same `driver_checks.h` helpers with broad plausibility windows.

### Integration tier

Validate continuous runtime behaviour, acquisition cadence, repeated-sample
plausibility. Don't use `driver_checks.h` — assert time-based properties
directly.

Not every driver needs an integration suite immediately, but sensor drivers
with continuous acquisition modes should strongly prefer one.

---

## Guidelines

* Prefer testing public driver APIs (`begin()`, `deviceId()`, `temperature()`,
  etc.).
* Keep native tests deterministic.
* Keep hardware unit tests short and fail-fast.
* Use integration tests for time-based behavioural assertions.
* Avoid duplicate assertions across tiers unless they validate different
  contexts.
* Add new mocks only when a driver cannot be meaningfully tested without them.

---

## Notes

* Native tests are CI-friendly and hardware-free.
* Hardware unit tests require a connected STeaMi board.
* Integration tests are slower by design.
* All three tiers are complementary and together provide the repository's
  driver confidence model.
