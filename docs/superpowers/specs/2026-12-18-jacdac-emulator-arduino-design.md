# Arduino Jacdac module emulator — design

Issue: https://github.com/steamicc/arduino-steami-lib/issues/567 (second step of
https://github.com/steamicc/micropython-steami-lib/issues/786).

## Intent

The user wants two emulators of the KittenBot Jacdac kit A modules, one in MicroPython and one in
Arduino, so the same scenario suite can run against either one and the two cross-validate each
other. The MicroPython emulator is done (https://github.com/steamicc/micropython-steami-lib/pull/788).
This step adds the Arduino one.

**The contract is the MicroPython design**:
`docs/superpowers/specs/2026-12-18-jacdac-emulator-design.md` in micropython-steami-lib. It defines
the serial control protocol (commands, `OK <json>` / `ERR <msg>` answers, line rules), the module
model (six kinds, registers, events, restart counter, ids) and the timing rules (announces every
523 ms, 2 ms quiet rule, answer order). This document adds only what is specific to Arduino. Where
they differ, that design wins, except where this document says otherwise and gives the reason.

## Goals

- A sketch for a second STeaMi (a bench V1b) that emulates the six module kinds on the real
  Jacdac line, driven over its USB serial port with the same protocol.
- `hello` answers `{"protocol": 1, "impl": "arduino"}`. The PC client of micropython-steami-lib then
  skips its upload, and its 15-scenario suite runs **unchanged** with `--emulator-port` on this
  board.
- Bench: that suite passes 15/15 three times in a row against the Arduino emulator.
- Host-side native tests of the model and the command core, with no board.

## Non-goals

- Checking the tested board's physical layer (break, gap, final break), and dropping frames
  without a final break as STM32 modules do. This is a separate later step: the user chose parity
  first, then the physical layer.
- The scenario suite against the Arduino library (third step of micropython-steami-lib#786).
- Emulating the KittenBot firmware's quirks (micropython-steami-lib#784): like the MicroPython
  emulator, this one follows the Jacdac specification, so a run on real modules stays required
  before each release.

## Anti-goals

- Changing `lib/jacdac` to serve the emulator. The library is what gets tested; the emulator
  only reuses its frame and port code.
- Any behaviour that differs from the MicroPython emulator without a written reason: a
  difference between the two must point to a bug in one of them, which is the whole point of
  cross-validation.

## Approaches

- **A. A standalone sketch with its own C++ model, reusing `JacdacFrame` and the USART/DMA port of
  `lib/jacdac`** (chosen). It is a direct port of the MicroPython model and core, so the two can be
  compared line by line. Frame packing, CRC and packet parsing come from the library.
- **B. Build on the library's `JacdacBus` and `JacdacModule`.** Dropped: they are the client side
  (they read modules, they do not act as one). Serving modules would mean adding a device mode to
  the library, which is an anti-goal.
- **C. Generate the C++ model from the Python one.** Dropped: the model is small, and the
  generator would cost more than the port.

## Layout

```text
tests/jacdac_emulator/
├── main.cpp             # setup()/loop(): Serial, the port, the clock
├── EmulatorPort.{h,cpp} # the library's UART port, frames sent without cutting interrupts
├── ModuleModel.{h,cpp}  # kinds, registers, announces, events, restart counter
├── EmulatorCore.{h,cpp} # commands, line reader, answers, delayed actions, stats
├── Json.{h,cpp}         # the few JSON shapes the protocol needs (no library)
└── README.md
tests/native/test_jacdac_emulator/test_main.cpp
```

- `ModuleModel` and `EmulatorCore` are plain C++: no `Arduino.h`, the time is passed in as
  milliseconds, frames and text lines come out as return values. So the native env tests them on
  the host, like the MicroPython mock tests.
- Ids, kinds, register values, answer texts and error texts are **the same** as in the
  MicroPython emulator (`ee` + kind + five zero bytes + order). The scenario suite's
  foreign-device guard relies on the `ee` prefix.
- `READY {"protocol": 1}` is printed once at boot, as the MicroPython emulator does after its
  upload. The client does not need it for Arduino, but a human with a serial monitor does.

## Board side

- **Clock**: `millis()`, compared with unsigned differences (wraps after 49 days).
- **Loop**: read the available `Serial` bytes without blocking, read the port, feed both to the
  core, then send what the core says is due (frames on the port, lines on `Serial`). The 2 ms
  quiet rule uses the time of the last received byte and `receiving()`.
- **Frames are sent without cutting interrupts.** `JacdacUartPort::send()` runs under
  `noInterrupts()` to keep the frame contiguous for the STM32 receivers of the modules. On the
  emulator board, `Serial` is LPUART1 (instance 101) with its FIFO off, at 115200 baud, so a
  character arrives every 87 µs. A frame of 0.3 to 0.5 ms with interrupts off overruns it, and
  command characters are lost. The MicroPython emulator met the same problem and made the same
  choice (ruling R10 of micropython-steami-lib#788). `EmulatorPort` derives from
  `JacdacUartPort`, keeps its `begin()`, `read()` and `receiving()`, and overrides `send()` with
  the same sequence (push-pull, break, gap, bytes, wait for TC, final break, open drain) and the
  same constants from `SteamiJacdac_const.h`, without `noInterrupts()`.
- **The DMA interrupt** of the library calls `Jacdac.pollFromIsr()`. The emulator never starts
  the library's bus, whose port then stays null, so that call returns at once. The library's
  handler is kept.
- **Own frames**: the board receives its own frames (PB6 and PB7 are joined). As in the
  MicroPython emulator, only frames with the command flag count as received commands, so the
  emulator's own announces, reports and acks are ignored.

## Differences from the MicroPython emulator

- **Bounds on `click` and `after` (ruling R4).** `click` takes a count of 100 at most (`ERR count
  too large`). The list of delayed actions holds 256 entries at most (`ERR too many delayed
  actions`, for `click` and `after`; a `click` that would pass the cap adds nothing). `after`
  refuses a delay above 2147483647 ms (`ERR delay too large`). The MicroPython emulator has no
  cap but answers `ERR` on `MemoryError`; the Arduino build has no exceptions and cannot recover
  from heap exhaustion (about 185 KB, each delayed action costs about 64 bytes): the board would
  abort and stop answering.
- **Slot order (ruling R5).** Slots are a map sorted by id, where Python keeps insertion order.
  No visible effect: an answer comes only from the addressed slot and the library sorts devices
  by id.

## Build and flash

- `make jacdac-emulator` builds the sketch for the `steami` env with
  `PLATFORMIO_SRC_DIR=tests/jacdac_emulator` and prints the path of the `.bin`.
- The `.bin` is copied to the emulator board's `STeaMi` volume, after checking its Unique ID in
  `DETAILS.TXT`. `pio upload` is not used: several probes are plugged on the bench, and the
  bench rule is to flash by copying to the volume.
- The README gives the bench rules of the MicroPython emulator (every live session's "libre",
  cable with its 5 V wire cut, only the emulator on the line, boards given back under
  `battery_status`) and the command to run the suite from micropython-steami-lib.

## Tests

- Native (`make test-native/jacdac_emulator`, part of `make ci`): the module model (announce
  payloads, restart counter, events sent three times, GET/SET answers, muted answers) and the
  core (every command and its errors, line rules: empty line, 0x03 ignored, lines over 256
  characters dropped; delayed actions; stats counting only frames with the command flag). Each
  test mirrors a MicroPython mock test where one exists, so a difference in behaviour shows up as
  a test that one side has and the other fails.
- The sketch must compile in CI, so it cannot rot unseen. How it joins the existing build is the
  builder's call (an extra build in an existing job, or the examples compile script).
- Bench: micropython-steami-lib's `make test-jacdac-emulated PORT=<tested board>
  EMULATOR_PORT=<Arduino emulator board>`, 15/15 three times.

## Left to the builder

- The exact split of `EmulatorCore` (line reader, command table, delayed actions).
- The JSON writer's shape, as long as the output matches the MicroPython emulator's (key order
  is free: the client parses JSON).
- How the native test compiles the emulator sources (include path or build filter).
