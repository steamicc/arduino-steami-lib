# Emulated Jacdac scenarios against the Arduino library: design

Issue: https://github.com/steamicc/arduino-steami-lib/issues/575 (third step of
https://github.com/steamicc/micropython-steami-lib/issues/786).

## Why

The Jacdac library of the STeaMi exists twice: `lib/jacdac` of micropython-steami-lib and
`lib/jacdac` of this repository, with the same API transposed. The MicroPython one is checked
by 16 scenarios against an emulator of the KittenBot kit A modules, with nobody at the bench
(`tests/test_jacdac_emulated_hardware.py` of micropython-steami-lib). The Arduino emulator of
this repository (`tests/jacdac_emulator`, arduino-steami-lib#568 and #574) passes the same
scenarios. The Arduino library has no such suite: its bench tests (`tests/hardware/test_jacdac`)
only check modules at rest.

This step runs the same scenarios against the Arduino library, so that both libraries are held
to the same behaviour (cross-validation), and so that the frames of the Arduino library meet the
physical layer check of the emulator.

|                     | MicroPython emulator | Arduino emulator      |
| ------------------- | -------------------- | --------------------- |
| MicroPython library | done                 | done                  |
| Arduino library     | not planned          | **this step**         |

## Goals

- The 16 scenarios of the MicroPython suite, with the same names, the same emulator actions,
  the same waits and the same expected values, run against the Arduino library on a STeaMi.
- The checks run on the PC, in pytest, so that the two suites can be read side by side.
- One command: `make test-jacdac-emulated PORT=<tested board> EMULATOR_PORT=<emulator board>`,
  the name the MicroPython repository uses.
- The scenario firmware is compiled by `make build`, so the CI keeps it building.
- The PC-side code (emulator client, board runner) has host tests that need no board.

## Non-goals

- The MicroPython emulator: the Arduino library faces the Arduino emulator only (user's call).
  This repository stays free of mpremote and of micropython-steami-lib sources.
- Imitating the KittenBot firmware, or replacing the run on real modules before a release
  (same limits as the MicroPython suite).
- Speed: waits stay as generous as in the MicroPython suite.

## Anti-goals

- Changing `lib/jacdac` to make a scenario pass. A scenario that exposes a library bug gets its
  own issue and pull request (see "When a scenario fails").
- Shortening waits or loosening an expected value to get a green run.
- A firmware or a test that needs someone at the bench.

## Approaches

The user chose the first one.

1. **Checks on the PC, in pytest (chosen).** One scenario firmware holds every scenario body in
   C++. The PC flashes it once, then for each scenario resets the board, sends `run <name>` on
   the serial port, drives the emulator on each `SYNC` line, and reads a JSON result. The pytest
   file follows the MicroPython file almost line for line. Cost: a copy of the emulator client in
   this repository, and pytest as a new pinned dependency.
2. **Checks on the board, in Unity.** The repository's usual format (`make test-integration/…`),
   with the asserts in C++. Cost: a custom PlatformIO test runner to drive the emulator, and the
   checks that read the emulator (traffic, frame shape) would still have to live on the PC.

Facing the MicroPython emulator as well was weighed and set aside (user's call): both emulators
already pass the same 16 scenarios against the MicroPython library, and only the Arduino one
checks the frame shape, where the Arduino library has the most to prove.

## Design

### Bench

As in `tests/jacdac_emulator/README.md`: two STeaMi wired Jacdac to Jacdac with the cable whose
5 V wire is cut, nothing else on the line. The emulator board runs the emulator firmware
(`make jacdac-emulator`, flashed by hand as today); the tested board runs the scenario firmware.
On this bench: emulator V1b …3744, tested board V1c …5819.

### Scenario firmware (`tests/jacdac_scenarios/`)

- A sketch built like the emulator: `PLATFORMIO_SRC_DIR=tests/jacdac_scenarios`, its own build
  directory `.pio/build-jacdac-scenarios`, a `make jacdac-scenarios` target, added to `make build`.
- Serial protocol, 115200 baud, one line per message:
  - at boot: `READY {"scenarios": [<names>]}`;
  - the PC sends `run <name>`; the firmware runs that scenario once: its `SYNC <x>` lines,
    whatever the library prints (`[STeaMi] … (J01)`), then `RESULT <json>` and `DONE`;
  - an unknown name answers `ERR unknown scenario <name>`; a second `run` before a reset answers
    `ERR reset first`.
- One scenario per boot: the PC resets the board (serial break of 1 s, the DAPLink resets the
  target) before each scenario, so every scenario starts from a fresh library, as `mpremote run`
  soft resets the board in the MicroPython suite.
- Scenario names are the MicroPython test names without `test_` and `_hardware`
  (`keycap_press_count_and_hold`…), plus `line_scan` for the foreign device check.
- The JSON written by a scenario has the shape of the `result` of its MicroPython twin, so the
  expected values carry over unchanged (ids as lowercase hex strings, NaN reported as a boolean
  where the MicroPython script does so).

### PC side (`tests/jacdac_emulated/`)

- `emulator.py`: the client of the emulator's text protocol, copied from
  `tests/runner/jacdac_emulator.py` of micropython-steami-lib and cut down to the Arduino path:
  pyserial transport, `hello` must answer `"impl": "arduino"`, the same command methods
  (`reset`, `plug`, `unplug`, `replug`, `restart`, `press`, `release`, `click`, `turn`,
  `level`, `magnet`, `mute`, `state`, `stats`, `after`, `physical`) and `EmulatorError`. Its
  header names the file it comes from.
- `board.py`: the tested board. `flash()` copies the scenario firmware onto the DAPLink volume
  whose `DETAILS.TXT` Unique ID matches the USB serial number of `--port`, checks that no
  `FAIL.TXT` appears and that `READY` arrives. It never uses `pio run -t upload`: OpenOCD picks
  any CMSIS-DAP probe, and the bench has several. `run(name, on_sync)` resets the board, waits
  for `READY`, sends `run <name>`, calls `on_sync[x]()` on each `SYNC x` line, and returns
  `(result, lines)`; it fails if a handler never ran, as the MicroPython `run()` does.
- `conftest.py`: the options `--port`, `--emulator-port` and `--no-flash` (reuse what the board
  already runs); the session fixtures start the emulator and flash the board once.
- `test_jacdac_emulated_hardware.py`: the 16 scenarios, skipped unless both ports are given.
  Each test keeps the docstring, the emulator actions and the asserts of its MicroPython twin.
  The file header says which MicroPython commit it mirrors.
- Host tests (`test_*_host.py`): the client and the board runner against fake serial ports
  (protocol lines, `SYNC` dispatch, missing handler, volume lookup by Unique ID, `FAIL.TXT`).

### Transposition

The Arduino API is the MicroPython one in camelCase (`wasPressed`, `getPresses`, `numPixels`,
`chooseByGesture`, `identify`…). Where a MicroPython script reads the bus directly, the firmware
uses the Arduino equivalent: `Jacdac.deviceCount()` and `Jacdac.device(i)` (`id`, `services`,
`serviceCount`, `mute`), `JacdacBus::set`. The module names of the discovery scenario have no
public accessor: the firmware takes them from `Jacdac.printDevices(Print&)` written into a
buffer (designer's call, keeps `lib/jacdac` untouched). The line scan, the restart retry
(`restart_after_settling`) and the register reads of the emulator state stay on the PC and are
copied as they are.

### Make and dependencies

- `make test-jacdac-emulated PORT=… EMULATOR_PORT=…` runs the hardware file;
  `make test-jacdac-host` runs the host tests. `make ci` includes `test-jacdac-host`.
- `pytest==9.2.0` (the version of micropython-steami-lib) is pinned in `requirements.txt`, with a
  `.venv/bin/pytest` rule like the other tools. pyserial is already pinned.
- The CI runs the host tests: one step in `.github/workflows/tests.yml`, next to the Python
  tooling tests (designer's call; the other sessions are told before, as for any shared
  workflow).

### When a scenario fails

A failure on the bench is first checked against the MicroPython suite on the same bench (same
emulator, same cable). If the MicroPython library passes and the Arduino one fails, it is an
Arduino library bug: it gets an issue, and its fix goes in its own pull request, merged before
this one. If the fix is large, the scenario is marked `xfail` with the issue link, and the user
decides whether this pull request waits (designer's call).

## Success

- `make test-jacdac-emulated` passes 16/16 on the bench, twice in a row.
- In the frame shape scenario, the emulator reports `unmeasured`, `lost_samples`, `dropped` and
  `would_panic` at 0 for the Arduino library's frames; the measures are printed, as in the
  MicroPython suite.
- `make ci` passes with the host tests; the CI builds the scenario firmware.

## Left to the builder

- How the C++ scenarios are split across files, and the JSON writer (the emulator's `Json`
  helper may move to `tests/shared` if both firmwares use it).
- Timeouts of the board runner (boot, `READY`, `DONE`), within the MicroPython suite's
  `SCRIPT_TIMEOUT` of 60 s per scenario.
- Whether `--no-flash` also checks that the board runs the firmware just built (for example a
  build id in `READY`).

## Constraints

- Shared boards: an explicit "libre" from every live session before flashing or resetting either
  board; both boards given back under `battery_status`.
- Code and docs in English; commits `test(jacdac): <Description.>`; SPDX header and
  clang-format for the C++, ruff 0.17.6 for the Python.
