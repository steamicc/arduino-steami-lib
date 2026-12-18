# Arduino Jacdac module emulator — implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An Arduino sketch for a second STeaMi that emulates the KittenBot Jacdac kit A modules with the same serial protocol as the MicroPython emulator, so micropython-steami-lib's 15-scenario suite runs unchanged against it.

**Architecture:** A plain C++ module model, command core and frame scanner (no `Arduino.h`, time passed in), ported from the MicroPython emulator and tested in the native env; a thin board layer (`main.cpp`, `EmulatorPort`) that reuses `JacdacFrame` and `JacdacUartPort` from `lib/jacdac`.

**Tech Stack:** C++17, PlatformIO (`steami` and `native` envs), Unity, STM32duino.

**Spec:** `docs/superpowers/specs/2026-12-18-jacdac-emulator-arduino-design.md`. Its contract is the MicroPython design, `docs/superpowers/specs/2026-12-18-jacdac-emulator-design.md` in micropython-steami-lib.

## Global Constraints

- **Behaviour reference:** micropython-steami-lib at commit `a57101a`. Read it without touching the shared clone: `git -C /home/nedjar/sandbox/steamicc/micropython-steami-lib show a57101a:<path>`. Paths: `tests/jacdac_emulator/jacdac_model.py`, `tests/jacdac_emulator/emulator_core.py`, `tests/jacdac_emulator/jacdac_emulator.py`, `tests/test_jacdac_model_mock.py`, `tests/test_jacdac_emulator_core_mock.py`, `tests/test_jacdac_emulator_wire_mock.py`, and the design doc above. Constants, ids, register keys and values, answer shapes and the error texts that the Python raises with a fixed string are copied **verbatim**. Texts Python builds itself (a failed `int()` or `float()`) are free, as long as the answer starts with `ERR `.
- `hello` answers `{"protocol": 1, "impl": "arduino"}`; the board prints `READY {"protocol": 1}` once at boot.
- Ids: `ee` + kind number (2 hex digits) + `0000000000` + order (2 hex digits), 16 hex digits in all.
- Rounding of `level`: Python's `round()`, ties to even: `std::nearbyint` on `double` (not `lround`).
- Time: `uint32_t` milliseconds, compared as `static_cast<int32_t>(a - b) >= 0`.
- No change under `lib/`. New code lives in `tests/jacdac_emulator/` and `tests/native/test_jacdac_emulator_*/`.
- Every `.h`/`.cpp`: first line `// SPDX-License-Identifier: GPL-3.0-or-later`; headers use `#pragma once`; `make format-check` (clang-format, Google based, indent 4, 100 columns) passes.
- Model, core and scanner include no Arduino header: they build in the native env.
- Commits: `test(jacdac): <Description with a capital letter and a final period.>`, header ≤ 78 characters, no attribution lines, never `[skip ci]`. Branch `test/jacdac-emulator`, never pushed by a task.
- Native suites run with `make test-native/<name>` (the Makefile finds `tests/native/test_<name>/` on its own).

## Review Focus

1. A command arriving on `Serial` while the emulator sends a frame must lose no character: `EmulatorPort::send()` must not call `noInterrupts()` (Task 5, checked on the bench in Task 6).
2. Garbage numbers in `level`, `turn`, `click`, `after` (`abc`, `1e400`, `nan`, `inf`, `3.5` for an integer, empty) give `ERR`, never a crash or undefined behaviour (Task 3 test `test_bad_numbers_are_errors`).
3. The clock wrapping at 2^32 ms does not stop the announces (Task 3 test `test_announces_survive_the_clock_wrap`).
4. Serial noise (bytes above 0x7F, 0x03, a line over 256 characters with no newline) leaves the reader bounded and the next line parsed (Task 2 tests).
5. `level` rounds like Python: light 30 % gives 19660 (`cc4c`), not 19661 (Task 3 test `test_level_rounds_ties_to_even`).

---

### Task 1: Module model

**Files:**
- Create: `tests/jacdac_emulator/ModuleModel.h`, `tests/jacdac_emulator/ModuleModel.cpp`
- Test: `tests/native/test_jacdac_emulator_model/test_main.cpp` (includes `../../jacdac_emulator/ModuleModel.cpp`)

**Interfaces:**
- Produces:
  ```cpp
  using Bytes = std::vector<uint8_t>;
  using RegKey = std::pair<uint8_t, uint16_t>;            // (service index, register)
  struct OutPacket { uint8_t index; uint16_t command; Bytes payload; };
  struct Logged { uint8_t index; uint16_t code; Bytes payload; };  // writes: code = register
  struct KindInfo { const char* name; uint8_t number; std::vector<uint32_t> services;
                    uint32_t product; std::vector<std::pair<RegKey, Bytes>> registers; };
  const KindInfo* findKind(const std::string& name);       // nullptr if unknown
  class ModuleModel {
   public:
    ModuleModel(const std::array<uint8_t, 8>& id, const KindInfo& kind);
    std::array<uint8_t, 8> id; const KindInfo* kind;
    std::map<RegKey, Bytes> registers;                     // defaults + (0, 0x181) product
    uint8_t restarts = 1, counter = 0;
    bool answersGets = true, acks = true, silent = false;
    std::vector<Logged> writes, commands;
    Bytes announcePayload() const;
    void climb();
    void resetRegisters();                                 // back to the kind's defaults
    std::vector<OutPacket> handle(uint8_t flags, const uint8_t* deviceId, uint8_t index,
                                  uint16_t command, const uint8_t* payload, uint8_t len,
                                  uint16_t crc);
    OutPacket event(uint8_t index, uint8_t code);
  };
  ```
  Only the emulator's use of `ModuleModel` is ported: no `answers_services`, no `ack_after`.

- [ ] **Step 1: Write the failing tests**, ported from `test_jacdac_model_mock.py` where they apply, plus:
  `test_kinds_match_the_micropython_table` (six kinds, numbers 1–6, services, products and default registers of `KINDS`, e.g. ring `(1,0x182)=0800`, `(1,0x007)=c800`, `(1,0x002)` 24 zero bytes; every kind has `(0,0x181)` = product, little-endian);
  `test_announce_payload_carries_the_restart_counter_and_services` (rotary, restarts 3: `03 00 00 00` then `c9 29 fa 10`, `63 a2 73 14`);
  `test_climb_stops_at_15`;
  `test_frames_without_the_command_flag_are_ignored`;
  `test_broadcast_is_dropped_without_the_aa_mark_and_ignored_with_it`;
  `test_get_answers_the_register_and_mute_get_silences_it`;
  `test_set_records_the_write_and_acks_only_when_asked` (flag 0x02 → one packet `(0x3F, crc, {})`; `acks = false` → none);
  `test_silent_module_answers_nothing`;
  `test_other_commands_are_logged`;
  `test_event_counter_runs_1_to_127_then_wraps_to_1` (command `0x8000 | counter << 8 | code`).

- [ ] **Step 2: Run** `make test-native/jacdac_emulator_model` — expected: build fails (no `ModuleModel.h`).

- [ ] **Step 3: Implement `ModuleModel.h`/`.cpp`** as a direct port of `jacdac_model.py`.

- [ ] **Step 4: Run** `make test-native/jacdac_emulator_model` and `make format-check` — expected: PASS.

- [ ] **Step 5: Commit** — `test(jacdac): Add the module model of the Arduino Jacdac emulator.`

### Task 2: Line reader, JSON and the plugging commands

**Files:**
- Create: `tests/jacdac_emulator/Json.{h,cpp}`, `tests/jacdac_emulator/EmulatorCore.{h,cpp}`
- Test: `tests/native/test_jacdac_emulator_core/test_main.cpp` (includes the three emulator `.cpp` files)

**Interfaces:**
- Consumes: Task 1.
- Produces:
  ```cpp
  class LineReader {                          // MAX_LINE = 256
   public:
    std::vector<std::string> feed(const char* data, size_t n);  // 0x03 dropped, "\r" stripped
  };
  struct Slot { ModuleModel model; bool announcing = true; uint32_t nextAnnounce;
                uint8_t announced = 0; uint32_t gets = 0, dropped = 0; };
  struct DuePacket { std::array<uint8_t, 8> id; uint8_t index; uint16_t command; Bytes payload; };
  class Emulator {
   public:
    explicit Emulator(const char* impl = "arduino");
    std::string execute(const std::string& line, uint32_t nowMs);   // "OK {...}" or "ERR ..."
    void receive(uint8_t flags, const uint8_t* deviceId, const std::vector<JacdacPacket>& packets,
                 uint16_t crc, uint32_t nowMs);                     // Task 3
    const std::vector<DuePacket>& due(uint32_t nowMs);             // Task 3
    void badCrc(uint32_t n = 1);
  };
  ```
  `Json` is a small writer (objects, arrays, strings, integers, booleans) whose output `json.loads` reads; key order is free. `JacdacPacket` comes from `JacdacFrame.h`.

- [ ] **Step 1: Write the failing tests**, ported from `test_jacdac_emulator_core_mock.py` for: `hello`, `reset`, `plug` (default ids `ee01000000000001`, `ee01000000000002` for a second keycap, explicit id, `ERR unknown kind`, `ERR id already plugged`, wrong argument count), `unplug`, `replug`, `state` (keys `kind`, `plugged`, `restarts`, `registers` as `"%d:%03x"` → hex, `writes`, `commands`, `dropped`, `gets`; logs cleared after a read), `stats` (keys `frames`, `gets`, `sets`, `commands`, `bad_crc`; reset after a read), `ERR empty command`, `ERR unknown command <word>`, `ERR unknown module <id>`. Line reader: `test_reader_drops_ctrl_c`, `test_reader_strips_cr`, `test_reader_keeps_a_partial_line`, `test_overlong_line_is_dropped_and_the_next_one_read` (300 characters without newline, then `hello\n` → one line `hello`), `test_complete_overlong_line_is_dropped`. The tests parse the JSON part of `OK` with a minimal checker (substring or a tiny parser in the test), not with string equality of the whole answer.

- [ ] **Step 2: Run** `make test-native/jacdac_emulator_core` — expected: build fails.

- [ ] **Step 3: Implement** `Json`, `LineReader` and `Emulator` with the commands above, porting `emulator_core.py` (`MAX_LOG = 32` trimming included). Non-printable or above-0x7F characters never reach the reader: Task 5 maps them to `?`.

- [ ] **Step 4: Run** `make test-native/jacdac_emulator_core` and `make format-check` — expected: PASS.

- [ ] **Step 5: Commit** — `test(jacdac): Add the command core of the Arduino Jacdac emulator.`

### Task 3: Packets, timing and the input commands

**Files:**
- Modify: `tests/jacdac_emulator/EmulatorCore.{h,cpp}`
- Test: `tests/native/test_jacdac_emulator_core/test_main.cpp`

**Interfaces:**
- Consumes: Task 2 (`receive`, `due` declared there).
- Produces: `due()` returns answers first, then announces, then events due (same order as the Python); an idle call (nothing queued, no announce due) returns a shared empty vector without allocating. Constants verbatim: `ANNOUNCE_MS 500`, `EVENT_COPIES 3`, `EVENT_SPACING_MS 20`, `CLICK_DOWN_MS 50`, `CLICK_PERIOD_MS 100`, `BUTTON_PRESSURE 0x101`, `"restart not visible yet"`.

- [ ] **Step 1: Write the failing tests**, ported from `test_jacdac_emulator_core_mock.py` for: announces (first at plug time, then every 500 ms, counter climbing to 15, `restarts` in `state` = last announced), `receive` counting only frames with flag 0x01 in `stats.frames`, GET answer queued then sent by `due`, SET with ack, `press`/`release` (pressure `ffff`/`0000`, event code 1/2 sent 3 times 20 ms apart), `click` and `click <id> 3` timing, `turn` (int32 wrap), `level` for light, slider, magnet (and `ERR` for other kinds), `magnet in|out`, `mute get|ack|none`, `restart` (`ERR restart not visible yet`, `ERR module is unplugged`, registers back to defaults, counter back to 1), `after` (delayed command, delayed `reset` dropping older actions, delayed `click` keeping its timing), idle `due` returning the shared empty value. Plus the Review Focus tests: `test_bad_numbers_are_errors`, `test_announces_survive_the_clock_wrap` (plug at `0xFFFFFF00`, announces still every 500 ms after 0), `test_level_rounds_ties_to_even` (light 30 → `cc4c`; slider 50 → high byte 128).

- [ ] **Step 2: Run** `make test-native/jacdac_emulator_core` — expected: the new tests fail.

- [ ] **Step 3: Implement** `receive`, `due`, the delayed actions and `press`, `release`, `click`, `turn`, `level`, `magnet`, `mute`, `restart`, `after`, porting `emulator_core.py`. Numbers: `strtol`/`strtod` with the whole word consumed, finite values only.

- [ ] **Step 4: Run** `make test-native/jacdac_emulator_core` and `make format-check` — expected: PASS.

- [ ] **Step 5: Commit** — `test(jacdac): Give the Arduino Jacdac emulator its timing and inputs.`

### Task 4: Frame scanner

**Files:**
- Create: `tests/jacdac_emulator/FrameScanner.{h,cpp}`
- Test: `tests/native/test_jacdac_emulator_scanner/test_main.cpp`

**Interfaces:**
- Consumes: `Emulator::receive`, `Emulator::badCrc` (Tasks 2–3); `jacdacFrameEnd`, `jacdacNextPacket` from `JacdacFrame.h`.
- Produces:
  ```cpp
  class FrameScanner {                         // KEEP = 512, MAX_SIZE = 240
   public:
    void feed(const uint8_t* data, size_t n, Emulator& emulator, uint32_t nowMs);
  };
  ```
  Port of `EmulatorBus._scan` in `jacdac_emulator.py`: whole frames go to `receive`; one run of skipped bytes that are not all `0x00` counts one `badCrc`; a tail that may still be a frame (size byte 4–240, not enough bytes yet) waits for the next feed; at most `KEEP` bytes are kept.

- [ ] **Step 1: Write the failing tests**, ported from the scanning tests of `test_jacdac_emulator_wire_mock.py`: one frame → one `receive`; two frames in one feed; a frame split across two feeds; break bytes (`0x00`) between frames count nothing; garbage then a frame counts one bad run; garbage then a frame split across two feeds counts one bad run; a corrupted CRC counts one bad run; more than 512 bytes of noise keep the buffer bounded. Frames are built with `jacdacPackFrame`.

- [ ] **Step 2: Run** `make test-native/jacdac_emulator_scanner` — expected: build fails.

- [ ] **Step 3: Implement `FrameScanner`.**

- [ ] **Step 4: Run** `make test-native/jacdac_emulator_scanner` and `make format-check` — expected: PASS.

- [ ] **Step 5: Commit** — `test(jacdac): Find the frames of the line in the Arduino Jacdac emulator.`

### Task 5: Board sketch, build target and README

**Files:**
- Create: `tests/jacdac_emulator/EmulatorPort.{h,cpp}`, `tests/jacdac_emulator/main.cpp`, `tests/jacdac_emulator/README.md`
- Modify: `Makefile` (new target `jacdac-emulator`, and `build` depends on it)

**Interfaces:**
- Consumes: Tasks 1–4; `JacdacUartPort` (`begin`, `read`, `receiving`), `jacdacPackFrame`, constants `JACDAC_BREAK_US`, `JACDAC_GAP_US`, `JACDAC_FINAL_BREAK_US` from `lib/jacdac`.
- Produces: `class EmulatorPort : public JacdacUartPort { public: void send(const uint8_t* frame, size_t n) override; };` — the same register sequence as `JacdacUartPort::send()` (push-pull, low for the break, gap, bytes on TXE, wait for TC, low for the final break, open drain again) **without** `noInterrupts()`/`interrupts()`, with a comment giving the reason (the `Serial` LPUART1 has no FIFO at 115200 baud: a frame with interrupts off loses command characters).

- [ ] **Step 1: Write `main.cpp`.** `setup()`: `Serial.begin(115200)`, `port.begin()`, print `READY {"protocol": 1}`. `loop()`: read at most 256 available `Serial` bytes (above 0x7F → `?`), read the port into the scanner (note the time of the last byte received), and when `!port.receiving()` and at least 2 ms passed since the last byte, send every `due(millis())` packet as `jacdacPackFrame(..., flags 0x00, ...)`; then feed the text to the reader and print each `execute()` answer with `Serial.println`. The library bus is never started.

- [ ] **Step 2: Add the Makefile target.** `jacdac-emulator` runs `PLATFORMIO_SRC_DIR=tests/jacdac_emulator PLATFORMIO_BUILD_DIR=.pio/build-jacdac-emulator $(PIO) run -e steami` and prints the `.bin` path; `build` gains it as a prerequisite, so CI's `make build` compiles the sketch without a workflow change.

- [ ] **Step 3: Write the README**: what it is (link to the design), the build command, flashing by copying the `.bin` to the emulator board's volume after checking its Unique ID in `DETAILS.TXT` (never `pio upload` on the bench), the bench rules (every live session's "libre", cable with its 5 V wire cut, only the emulator on the line, boards given back under `battery_status`), the suite command run from micropython-steami-lib (`make test-jacdac-emulated PORT=<tested board> EMULATOR_PORT=<this board>`), and the limit (Jacdac specification, not the KittenBot firmware; real modules before each release).

- [ ] **Step 4: Run** `make jacdac-emulator`, `make build`, `make format-check`, `make check-spdx`, `make test-native` — expected: all pass, the `.bin` exists.

- [ ] **Step 5: Commit** — `test(jacdac): Build the Arduino Jacdac emulator for a bench board.`

### Task 6: Bench (controller, with the user)

Not delegated: it needs the boards.

- [ ] Ask every live session for "libre" on the emulator V1b and the tested board; wait for each explicit answer.
- [ ] Copy the `.bin` to the emulator V1b's volume (check `DETAILS.TXT`); the tested board runs the current MicroPython firmware release.
- [ ] From micropython-steami-lib `main`: `make test-jacdac-emulated PORT=<tested> EMULATOR_PORT=<V1b>` three times; expected 15 passed each time.
- [ ] Give both boards back under `battery_status` (volume back, no `FAIL.TXT`, serial output at 115200), notify the sessions.
- [ ] `make ci`, push, PR "Closes #567", merge when green, notify the sessions.
