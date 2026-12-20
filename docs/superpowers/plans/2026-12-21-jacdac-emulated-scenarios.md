# Emulated Jacdac scenarios against the Arduino library: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development
> (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use
> checkbox (`- [ ]`) syntax for tracking.

**Goal:** Run the 16 scenarios of the MicroPython emulated suite against `lib/jacdac` of this
repository, on a STeaMi, facing the Arduino Jacdac emulator.

**Architecture:** A scenario firmware (`tests/jacdac_scenarios/`) holds every scenario body in
C++ and runs one per boot on a serial command. A pytest suite (`tests/jacdac_emulated/`)
flashes it, resets the board before each scenario, drives the emulator on each `SYNC` line and
checks the JSON result, line for line like the MicroPython file.

**Tech Stack:** C++ (Arduino, PlatformIO env `steami`), Python 3 (pytest 9.2.0, pyserial 3.5),
Make, GitHub Actions.

**Spec:** `docs/superpowers/specs/2026-12-21-jacdac-emulated-scenarios-design.md`. Issue:
https://github.com/steamicc/arduino-steami-lib/issues/575.

**Reference (read, never copy blindly):** the MicroPython suite at micropython-steami-lib
commit `801b460`, from the shared clone (read only, no checkout):

```bash
git -C ~/sandbox/steamicc/micropython-steami-lib show 801b460:tests/test_jacdac_emulated_hardware.py
git -C ~/sandbox/steamicc/micropython-steami-lib show 801b460:tests/runner/jacdac_emulator.py
git -C ~/sandbox/steamicc/micropython-steami-lib show 801b460:tests/test_jacdac_emulator_client_mock.py
```

## Global Constraints

- Scenario names, emulator actions, waits (ms) and expected values are those of the
  MicroPython file at `801b460`; never shorten a wait or loosen an expected value.
- `lib/jacdac` is not modified by this plan. A scenario that exposes a library bug stops the
  work and goes back to the controller (spec, "When a scenario fails").
- Code, comments and docs in English. Commits: `test(jacdac): <Capitalised description.>`,
  header ≤ 78 characters, no attribution line, never `[skip ci]`, no `!` nor `BREAKING CHANGE`.
- First line of every new C++ file: `// SPDX-License-Identifier: GPL-3.0-or-later`; of every
  new Python file: `# SPDX-License-Identifier: GPL-3.0-or-later`; headers use `#pragma once`.
  `make format-fix` (clang-format) and `.venv/bin/ruff check .` (ruff 0.17.6) pass.
- `pytest==9.2.0` is pinned in `requirements.txt`; `pyserial==3.5` is already there. Tools are
  installed by the `.venv/bin/<tool>` rules of the Makefile, never by hand.
- No board is touched by Tasks 1 to 4. Task 5 (bench) is run by the controller, after an
  explicit "libre" from every live session.
- Flashing is a copy onto the DAPLink volume whose `DETAILS.TXT` Unique ID is the USB serial
  number of `--port`; never `pio run -t upload`.

## Review Focus

1. Several STeaMi on the USB bus: the firmware must land on the volume of `--port` only, and
   an ambiguous or missing volume must stop with a message naming the serial number.
2. A board that never prints `READY` after a reset (wrong firmware, unplugged cable): the
   runner fails within its timeout, with the port and the last lines, never hangs.
3. A board flashed with an older scenario firmware under `--no-flash`: a scenario missing from
   `READY` fails with "rebuild and flash" in the message, not with a timeout.
4. Bytes left on the line by the previous scenario (its `DONE`, or a `READY` printed before the
   break): never taken for the next scenario's `READY`, `SYNC` or `RESULT`.
5. The emulator port answering something else than the Arduino emulator (MicroPython emulator,
   battery_status, nothing): `EmulatorError` saying which firmware to flash.

---

### Task 1: Emulator client, pytest tooling and CI step

**Files:**
- Modify: `requirements.txt` (add `pytest==9.2.0`, sorted with the others)
- Modify: `Makefile` (rule `.venv/bin/pytest`, targets `test-jacdac-host`, `ci`)
- Modify: `.github/workflows/tests.yml` (job `tooling`)
- Create: `tests/jacdac_emulated/emulator.py`
- Create: `tests/jacdac_emulated/test_emulator_host.py`

**Interfaces:**
- Produces, in `emulator.py` (imported as `from emulator import ...`: no `__init__.py` in
  `tests/jacdac_emulated/`, pytest's default import mode puts the folder on `sys.path`):
  - `class EmulatorError(Exception)`
  - `class JacdacEmulator(port: str, serial_factory=None)`; `serial_factory(port)` returns an
    object with `write(bytes)`, `read(n) -> bytes`, `in_waiting: int`, `close()`; default
    `serial.Serial(port, 115200, timeout=0)`.
  - `start(timeout: float = 2.0) -> None`, `stop() -> None` (safe twice),
    `capabilities: dict` (the `hello` answer), `command(line: str, timeout: float = 1.0) -> dict`
  - The command methods of the MicroPython client, same names, arguments and returns:
    `reset`, `plug(kind, device_id=None) -> str`, `unplug`, `replug`, `restart`, `press`,
    `release`, `click(device_id, n=1)`, `turn(device_id, clicks) -> int`, `level`, `magnet`,
    `mute`, `state -> dict`, `stats -> dict`, `after(ms, line)`, `physical(*args) -> dict`.

- [ ] **Step 1: Tooling.** Add `pytest==9.2.0` to `requirements.txt`. Add the rule, modelled on
  `.venv/bin/ruff`:

  ```make
  .venv/bin/pytest: requirements.txt | .venv
  	.venv/bin/pip install -c requirements.txt pytest pyserial
  	@test -x $@ && touch $@
  ```

  and the target `test-jacdac-host: .venv/bin/pytest` running
  `.venv/bin/pytest tests/jacdac_emulated -q -k host` (help text: "Run the host tests of the
  emulated Jacdac scenarios (no board)"). Append `test-jacdac-host` to the prerequisites and
  the help text of `ci`.

- [ ] **Step 2: Write the failing host tests** in `test_emulator_host.py`, with a `FakeSerial`
  that records writes and answers scripted lines. Port the Arduino-path tests of
  `tests/test_jacdac_emulator_client_mock.py` at `801b460` (drop every mpremote, upload and
  watchdog test), and make sure these exist:
  - `test_start_accepts_the_arduino_emulator`: answer
    `OK {"protocol":1,"impl":"arduino","physical":true}` → `capabilities["physical"] is True`;
    the first bytes written are `b"\nhello\n"`.
  - `test_start_refuses_another_emulator`: answer `OK {"protocol":1,"impl":"micropython"}` →
    `EmulatorError` whose message contains `make jacdac-emulator`.
  - `test_start_without_answer_fails_in_time`: no answer, `start(timeout=0.2)` raises
    `EmulatorError` in less than 1 s, message contains the port.
  - `test_command_returns_the_json_of_ok`: `plug("keycap")` sends `plug keycap\n` and returns
    the `id` of `OK {"id":"ee01"}`.
  - `test_err_raises_with_its_text`: `ERR unknown device` → `EmulatorError("unknown device")`.
  - `test_late_answer_is_not_taken_for_the_next_command`: a first command times out, its `OK`
    arrives late, the next command returns its own answer.

- [ ] **Step 3: Run them, expect failures.** `make test-jacdac-host` → collection errors
  (`ModuleNotFoundError: emulator`).

- [ ] **Step 4: Implement `emulator.py`.** The MicroPython client cut down to the Arduino path:
  same `_pump` / `_next_line` / `_purge` line sorting (kept prefixes `READY `, `OK `, `ERR `),
  same late-answer handling, pyserial instead of mpremote, no upload, no watchdog, no
  temporary folder. `start()` writes the probe, waits for `OK ` up to `timeout`, and raises
  `EmulatorError(f"{port} does not answer as the Arduino Jacdac emulator: flash it with make
  jacdac-emulator (tests/jacdac_emulator/README.md); recent lines: ...")` otherwise. `stop()`
  only closes the port (the Arduino emulator needs no Ctrl-C). Module docstring: "Copied from
  tests/runner/jacdac_emulator.py of micropython-steami-lib (801b460), Arduino path only."

- [ ] **Step 5: Run them, expect a pass.** `make test-jacdac-host` → all pass;
  `.venv/bin/ruff check .` → clean.

- [ ] **Step 6: CI step.** In `.github/workflows/tests.yml`, job `tooling`: add the
  `actions/setup-python` step of the `native` job (same pinned sha, same `python-version`)
  before the tests, then a step "Test the Jacdac scenario runner" running
  `python -m pip install -c requirements.txt pytest pyserial` and
  `python -m pytest tests/jacdac_emulated -q -k host`. Keep the existing steps unchanged.

- [ ] **Step 7: Commit.**
  `test(jacdac): Add the emulator client of the emulated scenarios.`

### Task 2: Board runner

**Files:**
- Create: `tests/jacdac_emulated/board.py`
- Create: `tests/jacdac_emulated/test_board_host.py`

**Interfaces:**
- Consumes: nothing from Task 1 but the `serial_factory` convention.
- Produces, in `board.py`:
  - `class BoardError(Exception)`
  - `usb_serial_number(port: str) -> str`: the `serial_number` of the
    `serial.tools.list_ports.comports()` entry whose `device` is `os.path.realpath(port)`;
    `BoardError` if none.
  - `find_volume(serial_number: str, roots: list[Path] | None = None) -> Path`: the folder
    `<root>/<name>` whose `DETAILS.TXT` holds the line `Unique ID: <serial_number>`; default
    roots `/run/media/$USER` and `/media/$USER`; `BoardError` naming the serial number when
    none or several match.
  - `class ScenarioBoard(port: str, serial_factory=None, volume_finder=find_volume,
    serial_number=None)`; `serial_number` defaults to `usb_serial_number(port)`.
    - `reset(timeout: float = 10.0) -> list[str]`: drops pending input
      (`reset_input_buffer()` on the port), holds a break for 1 s
      (`break_condition = True`, sleep 1, `False`), waits for a line `READY <json>` and returns
      its `"scenarios"` list.
    - `flash(firmware: Path, timeout: float = 60.0) -> None`: `BoardError` if the file is
      missing ("run make jacdac-scenarios"); closes the port, copies the file onto the volume,
      waits until the volume is back (its `DETAILS.TXT` readable again after the copy, at
      least 3 s after it), raises `BoardError` with the content of `FAIL.TXT` if one is there,
      reopens the port (the DAPLink re-enumerates; retry until `timeout`) and calls `reset()`.
    - `run(name: str, on_sync: dict | None = None, arg: str | None = None,
      timeout: float = 60.0) -> tuple[object, list[str]]`: `reset()`; `BoardError("the board
      firmware has no scenario {name}: rebuild and flash, or drop --no-flash")` if `name` is
      not listed; writes `run <name>[ <arg>]\n`; on each line: `SYNC <x>` calls
      `on_sync[x]()` if present, `RESULT <json>` sets the result, `DONE` ends, `ERR <text>`
      raises `BoardError(text)`; every line but `RESULT`/`DONE` goes into `lines`, `SYNC`
      included. Timeout → `BoardError` with the port and the last 8 lines. A handler of
      `on_sync` that never ran → `BoardError(f"the board never printed SYNC {missing};
      lines: {lines}")`.
    - `close() -> None` (safe twice).

- [ ] **Step 1: Write the failing host tests** in `test_board_host.py` with a fake port (the
  `FakeSerial` of Task 1 may move to a shared `fakes.py` in the same folder) that records
  writes and break changes and plays scripted lines after each break and each `run`:
  - `test_find_volume_picks_the_unique_id`: two folders under a `tmp_path` root with different
    Unique IDs → the matching one.
  - `test_find_volume_refuses_none_and_several`: no match, then two matches → `BoardError`
    whose message contains the serial number.
  - `test_reset_holds_a_break_of_one_second`: the recorded break is `True` then `False`, about
    1 s apart (monkeypatch `time.sleep` and check its argument), and returns the names of
    `READY {"scenarios":["a","b"]}`.
  - `test_reset_ignores_a_ready_printed_before_the_break`: a stale `READY` sitting in the input
    before `reset()` is dropped; the names come from the line after the break.
  - `test_reset_without_ready_fails_in_time`: no line → `BoardError` naming the port, in less
    than 1 s with `timeout=0.2`.
  - `test_run_dispatches_sync_and_returns_result`: lines `SYNC one`, `[STeaMi] x (J01)`,
    `SYNC two`, `RESULT {"a":1}`, `DONE` → both handlers called in order, result `{"a": 1}`,
    lines `["SYNC one", "[STeaMi] x (J01)", "SYNC two"]`; the line written is `run <name>\n`,
    and `run <name> ee01\n` with `arg="ee01"`.
  - `test_run_fails_on_a_missing_handler`: a handler for `three` never seen → `BoardError`
    containing `SYNC ['three']`.
  - `test_run_refuses_a_scenario_the_firmware_lacks`: `READY` without the name → `BoardError`
    containing `rebuild and flash`, and nothing written after the break.
  - `test_run_raises_on_err`: `ERR reset first` → `BoardError("reset first")`.
  - `test_flash_copies_to_the_volume_and_reports_fail_txt`: with a fake volume finder and a
    `tmp_path` volume, the firmware bytes land in it; a `FAIL.TXT` present after the copy →
    `BoardError` containing its text.

- [ ] **Step 2: Run them, expect failures.** `make test-jacdac-host` → `ModuleNotFoundError:
  board`.

- [ ] **Step 3: Implement `board.py`** to the interface above. The waits use
  `time.monotonic()` deadlines; the line reading reuses the same sorting idea as `emulator.py`
  (complete lines only, `\r\n` stripped, undecodable bytes replaced).

- [ ] **Step 4: Run them, expect a pass.** `make test-jacdac-host` and `ruff check .` clean.

- [ ] **Step 5: Commit.** `test(jacdac): Add the board runner of the emulated scenarios.`

### Task 3: Scenario firmware skeleton and the line scan

**Files:**
- Create: `tests/jacdac_scenarios/main.cpp` (serial protocol and dispatch)
- Create: `tests/jacdac_scenarios/Scenarios.h` (table and helpers)
- Create: `tests/jacdac_scenarios/ScenarioHelpers.cpp`
- Create: `tests/jacdac_scenarios/Json.cpp` (one line: `#include "../jacdac_emulator/Json.cpp"`,
  after the SPDX line and a comment saying why: one JSON writer for both firmwares, as the
  native tests include it)
- Create: `tests/jacdac_scenarios/ScenariosBus.cpp` (`line_scan` for now)
- Modify: `Makefile` (target `jacdac-scenarios`, prerequisite of `build`)

**Interfaces:**
- Consumes: `Json` of `tests/jacdac_emulator/Json.h` (`beginObject`, `endObject`,
  `beginArray`, `endArray`, `key`, `str`, `integer`, `boolean`, `centi`, `null`, `hex`, `text`).
- Produces, in `Scenarios.h`:
  - `struct Scenario { const char* name; void (*run)(const char* arg, Json& out); };`
  - `extern const Scenario SCENARIOS[]; extern const size_t SCENARIO_COUNT;` (defined in
    `main.cpp`, listing every scenario function declared in this header)
  - `void sync(const char* name);` prints `SYNC <name>` and flushes.
  - `void jsonId(Json& out, const uint8_t id[JACDAC_ID_SIZE]);` the id as lowercase hex
    (`jacdacHexId`).
  - `void jsonPercent(Json& out, float value);` `centi(lroundf(value * 100))`, or `null` when
    `value` is NaN (a NaN where a number is expected fails the pytest assert, readably).
  - `bool parseId(const char* hex, uint8_t id[JACDAC_ID_SIZE]);` 16 hex digits, false otherwise.
  - `const JacdacDevice* deviceById(const uint8_t id[JACDAC_ID_SIZE]);` `Jacdac.find(id)` after
    `Jacdac.poll()`. Re-find the device after every wait: `Jacdac.device(i)` references move
    when the bus sorts or forgets.
  - `void startBus();` `Jacdac.start()` unless `Jacdac.started()` (the MicroPython
    `jacdac.get_bus()`).
  - One `void scenario<CamelName>(const char* arg, Json& out);` per scenario, e.g.
    `scenarioLineScan`.
- Serial protocol (115200 baud, `Serial`, one line per message):
  - boot: `READY {"scenarios":[<every name of SCENARIOS, in table order>]}`;
  - `run <name>[ <arg>]` → the scenario's own lines, then `RESULT <json>` and `DONE`;
  - unknown name → `ERR unknown scenario <name>`; a `run` after one already ran →
    `ERR reset first`; any other line → `ERR unknown command`.
  - Library lines (`[STeaMi] …`, the sentence of `chooseByGesture`) reach `Serial` through the
    bus's default logger: do not change it.
  - No build id in `READY` (the spec leaves it open): a firmware older than the tests is caught
    by the scenario list (Review Focus 3).

- [ ] **Step 1: Make target.** Add, next to `jacdac-emulator`:

  ```make
  .PHONY: jacdac-scenarios
  jacdac-scenarios: .venv/bin/pio ## Build the emulated Jacdac scenario firmware (tests/jacdac_scenarios)
  	PLATFORMIO_SRC_DIR=tests/jacdac_scenarios PLATFORMIO_BUILD_DIR=.pio/build-jacdac-scenarios $(PIO) run -e steami
  	@echo "Firmware: .pio/build-jacdac-scenarios/steami/firmware.bin"
  ```

  and add `jacdac-scenarios` to the prerequisites and help text of `build`.

- [ ] **Step 2: Run it, expect a failure.** `make jacdac-scenarios` → no source to build.

- [ ] **Step 3: Implement** `main.cpp` (line reader on `Serial` with a 96-byte buffer, the
  protocol above, the table), the helpers, the `Json.cpp` shim, and `scenarioLineScan`:
  `startBus()`, `delay(1200)`, result = the array of the ids of
  `Jacdac.device(0 … deviceCount()-1)` (`jsonId`). Name: `line_scan`.

- [ ] **Step 4: Build, expect a pass.** `make jacdac-scenarios` and `make build` succeed;
  `make format-check` and `make check-spdx` pass. If the `steami` env does not find
  `lib/jacdac` or `STeaMi.h` from this source dir, fix it with flags local to this target
  (same mechanism as `jacdac-emulator`), never by changing the `steami` env.

- [ ] **Step 5: Commit.** `test(jacdac): Add the skeleton of the scenario firmware.`

### Task 4: The 16 scenarios, firmware and pytest

**Files:**
- Create: `tests/jacdac_scenarios/ScenariosModules.cpp` (discovery, keycap, rotary, slider and
  light, magnet, two of a kind, choose, identify)
- Create: `tests/jacdac_scenarios/ScenariosRing.cpp` (ring, restarted ring, mute ack)
- Modify: `tests/jacdac_scenarios/ScenariosBus.cpp` (restart clicks, unplug, mute get,
  traffic, frame shape)
- Modify: `tests/jacdac_scenarios/main.cpp` (table)
- Create: `tests/jacdac_emulated/conftest.py`
- Create: `tests/jacdac_emulated/test_jacdac_emulated_hardware.py`
- Create: `tests/jacdac_scenarios/README.md`
- Modify: `Makefile` (target `test-jacdac-emulated`)

**Interfaces:**
- Consumes: Task 1 `JacdacEmulator`, `EmulatorError`; Task 2 `ScenarioBoard`, `BoardError`;
  Task 3 `Scenarios.h`.
- Produces: the firmware scenario names, each the MicroPython test name without `test_` and
  `_hardware`: `discovery_names_the_six_modules`, `keycap_press_count_and_hold`,
  `rotary_position_and_push_button`, `slider_and_light_readings`,
  `magnet_events_and_strength`, `ring_pixels_brightness_and_power_share`,
  `restart_between_two_clicks_counts_both`, `restarted_ring_gets_brightness_and_cap_again`,
  `unplug_then_replug`, `two_of_a_kind_get_different_ids`, `choose_binds_the_clicked_one`,
  `faults_mute_get_gives_nan_until_next_announce`, `faults_mute_ack_makes_set_fail`,
  `identify_reaches_the_module`, `traffic_of_a_reading_loop_is_printed`,
  `frame_shape_of_a_reading_loop`, plus `line_scan`.

**Transposition rules** (each C++ body is its MicroPython script, statement for statement,
same `SYNC` names, same `delay()` values):

| MicroPython | Arduino |
| --- | --- |
| `KeycapButton()`, `RotaryButton()`, `Slider()`, `LightSensor()`, `MagnetSensor()`, `RgbRing(n)` | `JacdacKeycapButton`, `JacdacRotaryButton`, `JacdacSlider`, `JacdacLightSensor`, `JacdacMagnetSensor`, `JacdacRgbRing(n)` (locals of the scenario function) |
| `is_connected`, `was_pressed`, `was_released`, `is_pressed`, `get_presses`, `position`, `light_level`, `is_detected`, `was_detected`, `strength`, `fill((r, g, b))`, `clear`, `num_pixels`, `identify`, `device_id` | `isConnected`, `wasPressed`, `wasReleased`, `isPressed`, `getPresses`, `position`, `lightLevel`, `isDetected`, `wasDetected`, `strength`, `fill(r, g, b)`, `clear`, `numPixels`, `identify`, `deviceId` |
| `KeycapButton.choose('SYNC choose', timeout_ms=20000)` | `button.choose("SYNC choose", 20000)` on a `JacdacKeycapButton` |
| `jacdac.get_bus()` | `startBus()` |
| `d.services` (classes, control service excluded) | `services[0 … serviceCount-1]` (`index()` is 1-based: index 0 is the control service, not stored) |
| `jacdac.devices()` (pairs id, name) | the lines of `Jacdac.printDevices(p)` into a `Print` that appends to a `String`, each split at its first space into `[id, name]` |
| `dev.index_of(cls)`, `bus.set(dev, i, reg, bytes([v]))`, `dev.mute` | `d->index(cls)`, `Jacdac.set(*d, i, reg, &v, 1)`, `d->mute` with `d = deviceById(id)` re-found after each wait |
| `try: … finally: ring.clear()` | the body, then the clears and the `delay(300)`, in sequence |
| a reading `x` / `x != x` | `jsonPercent(out, x)` / `boolean(isnan(x))` |
| `position()` of the rotary (clicks) | `integer(lroundf(p))`, `null()` when NaN |
| ids as `bytes.fromhex(%r)` in the script | the id passed by the test as `arg` of `run` (`parseId`) |

**Result shapes** (identical to the MicroPython `result`): discovery
`{"classes": {"<id>": [<int>, …]}, "named": [["<id>", "<name>"], …]}`; keycap
`{"first","again","three","held","after","released"}`; rotary
`{"start","turned","presses","released"}`; slider and light `[[s1, l1], [s2, l2]]`; magnet
`[[is, was, strength], [is, was, strength], strength]`; ring and restarted ring: the pixel
count; restart clicks `[before, after]`; unplug
`{"bound","gone","reading_is_nan","back","level"}`; two of a kind `[id0, id1]`; choose
`[connected, id]`; mute get `{"normal","silent_is_nan","marked","unmarked","back"}`; mute ack
`{"failed","marked","again"}`; identify, traffic and frame shape `true`.

- [ ] **Step 1: Make target.**
  `test-jacdac-emulated: .venv/bin/pytest jacdac-scenarios` running
  `.venv/bin/pytest tests/jacdac_emulated/test_jacdac_emulated_hardware.py --port $(PORT)
  --emulator-port $(EMULATOR_PORT) -v -s` (help: "Run the emulated Jacdac scenarios (PORT=
  tested board, EMULATOR_PORT= emulator board)").

- [ ] **Step 2: `conftest.py`.** Options `--port`, `--emulator-port`, `--no-flash`; marker
  `hardware` registered in `pytest_configure`; session fixtures `jacdac_emulator` (skip
  without `--emulator-port`; `start()`, yield, `stop()`) and `scenario_board` (skip without
  `--port`; `ScenarioBoard(port)`, `flash(Path(".pio/build-jacdac-scenarios/steami/firmware.bin"))`
  unless `--no-flash`, yield, `close()`), paths relative to the repository root
  (`Path(__file__).parents[2]`).

- [ ] **Step 3: Write the hardware tests** in `test_jacdac_emulated_hardware.py`: the
  MicroPython file at `801b460` with its docstring adapted (scenario firmware instead of
  mpremote; header line "Mirrors tests/test_jacdac_emulated_hardware.py of
  micropython-steami-lib at 801b460."). Keep verbatim: the service class constants,
  `SCRIPT_TIMEOUT = 60`, `TOLERANCE = 0.5`, `pytestmark = pytest.mark.hardware`,
  `check_line_is_clean` (it runs `line_scan` instead of the `LINE_SCAN` script),
  `restart_after_settling`, `register`, the `emu` fixture, every test name, every `on_sync`
  dict, every emulator call and every assert. Changes only:
  - fixture `board(request, emu, scenario_board)` replaces `bridge`;
  - `run(board, name, on_sync=None, arg=None)` replaces `run(bridge, script, on_sync)`: it
    calls `board.run(name, on_sync, arg, timeout=SCRIPT_TIMEOUT)`, prints every line, and
    returns `(result, lines)`; the name is the test name without `test_` and `_hardware`;
  - the two mute tests pass the module id as `arg` instead of formatting it into a script.

- [ ] **Step 4: Run it without a board, expect skips.** `.venv/bin/pytest
  tests/jacdac_emulated -q` → host tests pass, 16 hardware tests skipped.

- [ ] **Step 5: Write the scenario bodies** following the transposition rules and the result
  shapes, and list all 17 in the table of `main.cpp`.

- [ ] **Step 6: Build, expect a pass.** `make jacdac-scenarios`, `make build`,
  `make format-check`, `make check-spdx`, `make tidy` (if it covers this folder), and
  `make test-jacdac-host` pass.

- [ ] **Step 7: README.** `tests/jacdac_scenarios/README.md`: what the firmware is, the serial
  protocol, the bench (pointer to `tests/jacdac_emulator/README.md`), the command
  `make test-jacdac-emulated PORT=… EMULATOR_PORT=…`, `--no-flash`, and the rule of the spec's
  "When a scenario fails". Add one line pointing to it in `tests/jacdac_emulator/README.md`.

- [ ] **Step 8: Commit.**
  `test(jacdac): Run the emulated scenarios against the Arduino library.`

### Task 5: Bench run (controller only)

**Files:** none, unless a run exposes a defect of Tasks 1 to 4.

- [ ] **Step 1: Ask for the boards.** "libre" from every live session for the V1b …3744
  (emulator) and the V1c …5819 (tested board).
- [ ] **Step 2: Flash the emulator** (`make jacdac-emulator`, copy of
  `.pio/build-jacdac-emulator/steami/firmware.bin` onto the …3744 volume, Unique ID checked).
- [ ] **Step 3: Run twice.** `make test-jacdac-emulated PORT=<…5819 by-id> EMULATOR_PORT=<…3744
  by-id>`, then again with `--no-flash` through
  `.venv/bin/pytest … --no-flash`. Expected both times: 16 passed; the `PHYSICAL` line of the
  frame shape scenario shows `unmeasured`, `lost_samples`, `dropped`, `would_panic` at 0.
- [ ] **Step 4: On a failure,** apply the spec's "When a scenario fails": run the MicroPython
  suite on the same bench; a library bug gets its own issue and pull request; the user decides
  on an `xfail`.
- [ ] **Step 5: Give the boards back** under `battery_status` (volume back, no `FAIL.TXT`,
  serial output at 115200) and tell the sessions.
- [ ] **Step 6: `make ci`** passes; the pull request (Closes #575) carries both run summaries.
