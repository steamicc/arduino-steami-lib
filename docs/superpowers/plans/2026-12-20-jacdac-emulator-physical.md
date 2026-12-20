# Jacdac emulator physical layer check — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The Arduino Jacdac emulator measures the shape of each frame the tested board sends, counts the deviations from the Jacdac windows, and drops the frames a module's receiver would drop, behind `physical on`.

**Architecture:** A timer-driven DMA copies `GPIOB->IDR` into a ring at 4 MHz (`LineSampler`). The samples become runs of one level (`RunExtractor`), the runs become frame shapes with decoded bytes (`LineDecoder`), and each shape gets a verdict from a model of jacdac-c's receiver (`ModuleReceiver`). `PhysicalCheck` keeps the counters, answers `physical`, and sits between `FrameScanner` and `Emulator` as a gate that holds a frame until its verdict is known. Everything but `LineSampler` and `main.cpp` builds in the native env.

**Tech Stack:** C++17, STM32duino 3.1.0 (STM32WB55, HAL/LL), PlatformIO native + Unity, pytest on the micropython-steami-lib side.

**Spec:** `docs/superpowers/specs/2026-12-20-jacdac-emulator-physical-design.md` (and, for the protocol it extends, `docs/superpowers/specs/2026-12-18-jacdac-emulator-arduino-design.md` here and `docs/superpowers/specs/2026-12-18-jacdac-emulator-design.md` in micropython-steami-lib).

## Global Constraints

- Every source file starts with `// SPDX-License-Identifier: GPL-3.0-or-later`; headers use `#pragma once`; clang-format (Google based, indent 4, 100 columns): `make format-check` passes.
- Commits: Conventional Commits, English, scope `jacdac`, description with a capital letter and a final period, header ≤ 78 characters, no attribution line, never `[skip ci]`, no `!` nor `BREAKING CHANGE`.
- No exceptions on the board build (the existing core returns `bool` plus an error string).
- Sampling rate 4 MHz: `SAMPLES_PER_US = 4`, one tick = 0.25 µs. All measures are kept in ticks and converted only for JSON.
- Spec windows, in µs, inclusive: start pulse 11–15, start-data gap 60–89, data-byte gap 0–80, data-end gap 0–80, end pulse 11–15, frame-to-frame gap ≥ 200.
- A start pulse is a low run longer than 9.5 µs (38 ticks) after the line was high for at least 20 µs (80 ticks).
- `rx_ready_us` default 10, range 0–200; `panic_window_us` default 1, range 0–20.
- Verdicts are kept 10 ms; a frame with no verdict is held at most 5 ms, then accepted and counted `unmeasured`.
- DMA1 channels 1 and 2 are taken (microphone, Jacdac USART1 RX). The sampler uses TIM2 and DMA2 channel 1, at an interrupt priority below LPUART1's.
- With the check off the sampler is not started and the emulator behaves exactly as on `main`.
- Hardware steps (flashing, bench) are run by the controller, never by a subagent, after a "libre" from every live session; boards are given back under `battery_status`.
- The bench: emulator V1b …3744, tested V1c …5819 (MicroPython), Jacdac cable with its 5 V wire cut.

## Review Focus

- A payload full of 0x00 bytes (9 µs low each): never taken for a start or end pulse. Test in Task 2.
- A frame split across two `feed()` calls of runs, at every boundary (inside a pulse, inside a byte, inside the gap before the end pulse): same shape as in one call. Test in Task 2.
- The emulator's own frames (no command flag) seen on the line: measured but never counted, never gated. Test in Task 4.
- `physical on` twice, `physical off` while frames are held, `reset` with frames held: held frames are delivered, not lost, and nothing is counted twice. Test in Task 4.
- A corrupted line (a frame that never ends, noise pulses of 2 µs): the decoder resynchronises on the next idle line and later frames are measured. Test in Task 2.

---

### Task 1: Runs from samples, and the sampler's feasibility on the board

**Files:**
- Create: `tests/jacdac_emulator/PhysicalConst.h`, `tests/jacdac_emulator/LineRuns.h`, `tests/jacdac_emulator/LineRuns.cpp`
- Create: `tests/jacdac_emulator/LineSampler.h`, `tests/jacdac_emulator/LineSampler.cpp`
- Test: `tests/native/test_jacdac_emulator_runs/test_main.cpp`

**Interfaces:**
- Produces:
  - `PhysicalConst.h`: `constexpr uint32_t SAMPLE_HZ = 4000000; constexpr uint32_t SAMPLES_PER_US = 4; constexpr uint8_t LINE_BIT = 0x80;` and every window and threshold of the Global Constraints as `constexpr uint32_t` in ticks (`START_PULSE_MIN_TICKS = 38` excluded value: a pulse must be `> 38`; `IDLE_MIN_TICKS = 80`; `SPEC_START_PULSE_MIN = 44`, `SPEC_START_PULSE_MAX = 60`, `SPEC_START_GAP_MIN = 240`, `SPEC_START_GAP_MAX = 356`, `SPEC_BYTE_GAP_MAX = 320`, `SPEC_END_GAP_MAX = 320`, `SPEC_END_PULSE_MIN = 44`, `SPEC_END_PULSE_MAX = 60`, `SPEC_FRAME_GAP_MIN = 800`).
  - `struct Run { uint8_t level; uint32_t ticks; };` (`level` is 0 or 1)
  - `class RunExtractor { public: void feed(const uint8_t* samples, size_t n, std::vector<Run>& out); void reset(); };` A run is emitted when the level changes; the run in progress is carried across calls. A level is `samples[i] & LINE_BIT ? 1 : 0`.
  - `class LineSampler { public: bool begin(); void end(); bool running() const; size_t drain(RunExtractor& ex, std::vector<Run>& out); uint64_t lostSamples(); };` `drain()` processes the ring from the last read position up to the DMA's current write position (from `CNDTR`), with the sampler's DMA interrupt masked; the half and full transfer interrupts call the same processing into an internal run queue that `drain()` empties first. `lostSamples()` = samples expected from the DWT cycle count since `begin()` (cycles × 4 MHz / `SystemCoreClock`) minus samples written, floored at 0.

- [ ] **Step 1: Write the failing tests** in `tests/native/test_jacdac_emulator_runs/test_main.cpp` (include `../../jacdac_emulator/LineRuns.cpp`):

```cpp
void test_runs_of_one_call() {  // 0x80 = high, 0x00 = low
    RunExtractor ex; std::vector<Run> out;
    uint8_t s[] = {0x80,0x80,0x00,0x00,0x00,0x80};
    ex.feed(s, sizeof s, out);
    TEST_ASSERT_EQUAL(2, out.size());           // the last run is still open
    TEST_ASSERT_EQUAL(1, out[0].level); TEST_ASSERT_EQUAL(2, out[0].ticks);
    TEST_ASSERT_EQUAL(0, out[1].level); TEST_ASSERT_EQUAL(3, out[1].ticks);
}
void test_run_carried_across_calls() {     // 3 low + 2 low in two calls = one 5-tick run
    RunExtractor ex; std::vector<Run> out;
    uint8_t a[] = {0x80,0x00,0x00,0x00}, b[] = {0x00,0x00,0x80};
    ex.feed(a, sizeof a, out); ex.feed(b, sizeof b, out);
    TEST_ASSERT_EQUAL(2, out.size()); TEST_ASSERT_EQUAL(5, out[1].ticks);
}
void test_other_bits_ignored() {           // only bit 7 is the line
    RunExtractor ex; std::vector<Run> out;
    uint8_t s[] = {0xff,0x7f,0x80,0x00};
    ex.feed(s, sizeof s, out);
    TEST_ASSERT_EQUAL(3, out.size());
}
void test_long_runs_word_skip() {          // 10,000 high then 1 low: one run of 10,000
    RunExtractor ex; std::vector<Run> out;
    std::vector<uint8_t> s(10000, 0x80); s.push_back(0x00); s.push_back(0x80);
    ex.feed(s.data(), s.size(), out);
    TEST_ASSERT_EQUAL(2, out.size()); TEST_ASSERT_EQUAL(10000, out[0].ticks);
}
```

- [ ] **Step 2: Run and see them fail** — `make test-native/jacdac_emulator_runs`; expected: compile error (no `LineRuns.cpp`).
- [ ] **Step 3: Implement `RunExtractor`** in `LineRuns.{h,cpp}`; skip runs of equal samples 4 bytes at a time (`0x80808080` / `0x00000000` with bit 7 masked) where aligned.
- [ ] **Step 4: Run** — `make test-native/jacdac_emulator_runs`; expected: 4 tests pass.
- [ ] **Step 5: Implement `LineSampler`** in `LineSampler.{h,cpp}` (board only, wrapped like `JacdacUartPort.cpp` in `#if defined(ARDUINO_ARCH_STM32) && !defined(UNIT_TEST)`): TIM2 update at 4 MHz from its clock (`ARR` from `HAL_RCC_GetPCLK1Freq()` and the timer clock doubling rule), DMAMUX request `DMA_REQUEST_TIM2_UP`, DMA2 channel 1, peripheral `&GPIOB->IDR` halfword, memory byte, circular, ring `16384` bytes; enable DWT `CYCCNT` in `begin()`; `DMA2_Channel1_IRQHandler` defined in this file.
- [ ] **Step 6: Build the firmware** — `make jacdac-emulator`; expected: builds (the sampler is linked but not yet called).
- [ ] **Step 7 (controller, board): feasibility.** In the scratchpad (not committed), a copy of `main.cpp` that also calls `sampler.begin()` in `setup()` and prints `lostSamples()` and the run count every second on `Serial`. Flash the V1b; on the V1c run a MicroPython loop that calls `position()` of a plugged rotary every 10 ms (plug it with `plug rotary` over the emulator's serial), while the PC sends `stats` lines without pause. Pass: `lostSamples()` stays 0 for 10 s and the run count grows. Fail: record a ruling and follow the fallback order of the spec (64 MHz `SystemClock_Config()` in the emulator sketch, then 2 MHz with `SAMPLES_PER_US = 2` and the reduced model); later tasks then use the constants from `PhysicalConst.h` unchanged.
- [ ] **Step 8: Commit**

```bash
git add tests/jacdac_emulator/PhysicalConst.h tests/jacdac_emulator/LineRuns.* tests/jacdac_emulator/LineSampler.* tests/native/test_jacdac_emulator_runs
git commit -m "test(jacdac): Sample the Jacdac line by DMA in the emulator."
```

### Task 2: Frame shapes from runs

**Files:**
- Create: `tests/jacdac_emulator/LineDecoder.h`, `tests/jacdac_emulator/LineDecoder.cpp`
- Create: `tests/native/helpers/JacdacLineSynth.h`
- Test: `tests/native/test_jacdac_emulator_decoder/test_main.cpp`

**Interfaces:**
- Consumes: `Run`, `PhysicalConst.h` (Task 1).
- Produces:
  - `struct FrameShape { uint32_t startPulse, startGap, maxByteGap; bool hasEnd; uint32_t endGap, endPulse; bool hasFrameGap; uint32_t frameGap; std::vector<uint8_t> bytes; std::vector<Run> runs; };` All durations in ticks. `runs` starts with the start pulse and ends with the end pulse (or the last byte's stop bit when `hasEnd` is false). `frameGap` is from the end of the previous frame's end pulse (any source) to this start pulse.
  - `class LineDecoder { public: void feed(const Run* runs, size_t n, std::vector<FrameShape>& out); void reset(); };`
  - Test helper `JacdacLineSynth.h`: `struct LineTiming { double startPulse = 11, startGap = 60, byteGap = 0, endGap = 0, endPulse = 12, idleBefore = 300; };` (µs) and `std::vector<Run> synthFrame(const std::vector<uint8_t>& bytes, const LineTiming& t)`: idle high, start pulse, gap, 8N1 bytes at 1 µs per bit with `byteGap` between them, `endGap`, end pulse, then 300 µs high; a negative `endPulse` means no end pulse.

Decoding rules (the spec's "Measures"): after a start pulse, the first falling edge starts byte 0; each byte is read at the middle of its ten bits; a stop bit read low, or a low run longer than 38 ticks starting where a start bit is expected, is the end pulse; `startGap` = end of the start pulse → first falling edge; `maxByteGap` = largest end-of-stop-bit → next falling edge; `endGap` = end of the last stop bit → start of the end pulse (0 when the pulse starts inside the stop bit); no end pulse within 200 µs of high line after the last byte → `hasEnd = false`, shape emitted. The decoder emits a shape only once its end pulse (or the 200 µs of high) has been seen.

- [ ] **Step 1: Write the failing tests** (include `LineRuns.cpp`, `LineDecoder.cpp`, the helper, and `jacdacPackFrame` from the library):

```cpp
void test_spec_frame_measured() {     // 11 / 60 / 0 / 0 / 12 µs → 44 / 240 / 0 / 0 / 48 ticks
    auto runs = synthFrame(getFrame16(), LineTiming{});
    auto s = decodeAll(runs);
    TEST_ASSERT_EQUAL(1, s.size());
    TEST_ASSERT_EQUAL(44, s[0].startPulse); TEST_ASSERT_EQUAL(240, s[0].startGap);
    TEST_ASSERT_EQUAL(0, s[0].maxByteGap); TEST_ASSERT_TRUE(s[0].hasEnd);
    TEST_ASSERT_EQUAL(0, s[0].endGap); TEST_ASSERT_EQUAL(48, s[0].endPulse);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(getFrame16().data(), s[0].bytes.data(), 16);
}
void test_784_columns() {             // the three columns of the spec's #784 table
    // module 11/46/0/12, MicroPython before #785 10/85/92/36, after #785 10/24/92/25
    // each decoded with the same bytes and with every measure within 1 tick of the synth
}
void test_zero_payload_not_a_pulse() {  // a set frame whose payload is 8 × 0x00
    // 16 + 8 bytes decoded, hasEnd true, endPulse 48
}
void test_no_end_pulse() {            // endPulse = -1 → hasEnd false, bytes complete
}
void test_split_feeds_same_shape() {  // every split point of the run list: same FrameShape
}
void test_resync_after_noise() {      // 2 µs low glitches, then a frame: the frame is measured
}
void test_frame_gap_between_two_frames() {  // two frames 250 µs apart → frameGap 1000 ticks
}
void test_long_frame() {              // 252 bytes, byteGap 3 µs → maxByteGap 12, all bytes
}
```

- [ ] **Step 2: Run and see them fail** — `make test-native/jacdac_emulator_decoder`.
- [ ] **Step 3: Implement `LineDecoder`** as a state machine over runs (idle → pulse → gap → bytes → end), carrying its state across `feed()` calls.
- [ ] **Step 4: Run** — expected: all decoder tests pass, and `make test-native/jacdac_emulator_runs` still passes.
- [ ] **Step 5: Commit** — `test(jacdac): Measure the shape of the frames on the emulator's line.`

### Task 3: The module receiver model

**Files:**
- Create: `tests/jacdac_emulator/ModuleReceiver.h`, `tests/jacdac_emulator/ModuleReceiver.cpp`
- Test: `tests/native/test_jacdac_emulator_receiver/test_main.cpp`

**Interfaces:**
- Consumes: `FrameShape`, `Run` (Tasks 1–2), `uint16_t jacdacCrc16(const uint8_t* buf, size_t start, size_t end)` of `lib/jacdac/src/JacdacFrame.h`.
- Produces:
  - `enum class Drop : uint8_t { None, Timeout, Short, Crc, Size, Uart };`
  - `struct ReceiverSettings { uint32_t rxReadyUs = 10; uint32_t panicWindowUs = 1; };`
  - `struct Verdict { Drop drop; bool wouldPanic; };`
  - `Verdict judgeFrame(const FrameShape& shape, const ReceiverSettings& s);`

The model, following `jd_physical.c` and `uart.c` literally (spec, "Module receiver model"):
1. Start pulse longer than 1 ms → `Timeout`.
2. The USART is enabled at `Te = end of start pulse + rxReadyUs`; it takes the first falling edge strictly after `Te` as a start bit, reads 8N1 at bit middles, and stops at the first stop bit read low (framing error at that bit's middle).
3. At `Te + 250 µs`: if the first 8 bytes received so far are all 0x00 (bytes not yet received count as 0x00) → `Timeout`; else the deadline is `Te + 250 µs + (bytes[2] + 12) × 12 µs + 60 µs`; no framing error by then → `Timeout`.
4. At the framing error: more than 256 bytes → `Uart`; `bytes[2] == 0` → `Short`; received < `bytes[2] + 12` → `Short`; CRC of bytes `2 .. bytes[2]+12` ≠ bytes 0–1 → `Crc`; `bytes[2] + 12 > 252` or a packet's service size `> 236` → `Size`; else `None`.
5. `wouldPanic` when the framing error is not inside the end pulse run and a falling edge lies in `(t_fe, t_fe + panicWindowUs]`.

- [ ] **Step 1: Write the failing tests:**

```cpp
void test_spec_frame_accepted()        { /* LineTiming{} → {None, false} */ }
void test_784_frames_accepted_by_default() { /* all three columns → Drop::None */ }
void test_short_gap_dropped_when_not_ready() {
    // after-#785 column (gap 24 µs) with rxReadyUs = 30 → drop != None
}
void test_no_end_pulse_times_out()     { /* endPulse = -1 → Timeout */ }
void test_late_data_times_out()        { /* startGap 300 µs → Timeout (no byte by Te + 250) */ }
void test_bad_crc_dropped()            { /* one payload bit flipped in the synth → Crc */ }
void test_mid_frame_error_with_edge_panics() {
    // rxReadyUs placed inside byte 3 so the USART locks on a data edge; panicWindowUs = 20
    // → wouldPanic true; same frame with panicWindowUs = 0 → false
}
```

- [ ] **Step 2: Run and see them fail** — `make test-native/jacdac_emulator_receiver`.
- [ ] **Step 3: Implement `judgeFrame`**; time positions come from walking `shape.runs`.
- [ ] **Step 4: Run** — expected: pass.
- [ ] **Step 5: Commit** — `test(jacdac): Judge each frame as a module's receiver would.`

### Task 4: The gate, the counters and the `physical` command

**Files:**
- Create: `tests/jacdac_emulator/PhysicalCheck.h`, `tests/jacdac_emulator/PhysicalCheck.cpp`
- Modify: `tests/jacdac_emulator/FrameScanner.{h,cpp}` (deliver raw frames to a sink), `tests/jacdac_emulator/EmulatorCore.{h,cpp}` (`physical` command, `hello` capability, `reset`), `tests/jacdac_emulator/Json.{h,cpp}` (`centi`, `null`)
- Test: `tests/native/test_jacdac_emulator_physical/test_main.cpp`; existing `test_jacdac_emulator_scanner` and `test_jacdac_emulator_core` stay green

**Interfaces:**
- Consumes: `FrameShape` (Task 2), `judgeFrame`, `ReceiverSettings`, `Verdict` (Task 3).
- Produces:
  - `class FrameSink { public: virtual ~FrameSink() = default; virtual void frame(const uint8_t* f, size_t n, uint32_t nowMs) = 0; virtual void badCrc() = 0; };`
  - `void deliverFrame(Emulator& e, const uint8_t* f, size_t n, uint32_t nowMs);` — the packet parsing and `Emulator::receive` call moved out of `FrameScanner::feed`.
  - `FrameScanner::feed(const uint8_t* data, size_t n, FrameSink& sink, uint32_t nowMs)`; the existing `feed(..., Emulator&, ...)` stays as an overload through a direct sink, so the scanner tests do not change.
  - `class LineControl { public: virtual ~LineControl() = default; virtual bool start() = 0; virtual void stop() = 0; virtual uint64_t lostSamples() = 0; };`
  - `class PhysicalCheck : public FrameSink { public: PhysicalCheck(Emulator& e, LineControl& line); void shapes(const std::vector<FrameShape>& s, uint32_t nowMs); void poll(uint32_t nowMs); bool on() const; bool command(const std::vector<std::string>& args, Json& out, std::string& err); void reset(uint32_t nowMs); void frame(...) override; void badCrc() override; };`
  - `Emulator::attachPhysical(PhysicalCheck* p)`; with a check attached, `hello` adds `"physical": true`, `physical ...` is dispatched to `PhysicalCheck::command`, and `reset` calls `PhysicalCheck::reset`.
  - `Json& Json::centi(int64_t hundredths)` writes exactly two decimals (`2425` → `24.25`, `1000` → `10.00`); `Json& Json::null()`.

Behaviour (spec, "Matching" and "Control protocol"):
- Check off: `frame()` calls `deliverFrame` at once.
- Check on: a frame without the command flag (byte 3 bit 0) is delivered at once and not counted. A command frame is looked up among the verdicts of the last 10 ms by its first 4 bytes; found → counted in `frames`, delivered if `drop == None`, else counted in `dropped` and `drop.<reason>`; `wouldPanic` adds to `would_panic`. Not found → held; `poll()` retries held frames and, after 5 ms, delivers them and counts `unmeasured`.
- `shapes()` turns each shape into a verdict entry (key = first 4 decoded bytes) and adds its out-of-spec counts when its byte 3 has the command flag; `frame_gap` is counted only when the previous shape was a command frame too.
- `physical on`: `line.start()`, counters cleared; `physical off`: held frames delivered, `line.stop()`; `reset`: like `physical off`, settings back to defaults. `physical rx_ready <us>` (0–200) and `physical panic_window <us>` (0–20), else `ERR value out of range`. `physical` answers the object of the spec, with `lost_samples` from `line.lostSamples()` and the `last` measures in µs via `centi` (ticks × 25), `null` for a missing measure; reading it clears the counters (not the settings, not `last`).

- [ ] **Step 1: Write the failing tests** with a fake `LineControl` and synthesized shapes (helper from Task 2, decoded by `LineDecoder`):

```cpp
void test_off_delivers_at_once();                 // stats.frames grows, physical counters 0
void test_on_accepted_frame_answers();            // shape then frame → get answered, frames 1
void test_on_dropped_frame_not_answered();        // rxReadyUs 30 + after-#785 shape → no answer, drop.<reason> 1
void test_frame_before_shape_is_held_then_delivered();  // frame, then shape 2 ms later → answered, unmeasured 0
void test_held_frame_times_out_unmeasured();      // frame, no shape, poll at +6 ms → answered, unmeasured 1
void test_own_frames_not_counted();               // flags 0x00 shape and frame → frames 0
void test_out_of_spec_counts_784_after_column();  // start_pulse, start_gap, end_gap, end_pulse = 1; byte_gap 0
void test_physical_reads_and_clears();            // second `physical` → counters 0, last kept
void test_hello_has_capability();                 // {"protocol": 1, "impl": "arduino", "physical": true}
void test_settings_range();                       // rx_ready 201 → ERR value out of range
void test_off_and_reset_release_held_frames();    // held frame answered after `physical off` and after `reset`
void test_on_twice_keeps_one_start();             // fake LineControl.start() called once per on/off cycle
void test_json_centi_and_null();                  // 2425 → 24.25, 1000 → 10.00, null
```

- [ ] **Step 2: Run and see them fail** — `make test-native/jacdac_emulator_physical`.
- [ ] **Step 3: Implement** the sink split in `FrameScanner`, `deliverFrame`, `Json::centi`/`null`, `PhysicalCheck`, and the `Emulator` hooks (a `physical` row in `COMMANDS[]` that answers `ERR unknown command` when no check is attached, so the MicroPython contract holds for a core without one).
- [ ] **Step 4: Run** — `make test-native/jacdac_emulator_physical`, `make test-native/jacdac_emulator_scanner`, `make test-native/jacdac_emulator_core`; expected: all pass.
- [ ] **Step 5: Commit** — `test(jacdac): Gate and count the frames by their shape in the emulator.`

### Task 5: Wire it into the firmware, document it, bench it

**Files:**
- Modify: `tests/jacdac_emulator/main.cpp`, `tests/jacdac_emulator/README.md`
- (board) no new file

**Interfaces:**
- Consumes: `LineSampler` (Task 1), `RunExtractor`, `LineDecoder`, `PhysicalCheck` (Tasks 2–4).

- [ ] **Step 1: Wire `main.cpp`**: a `LineControl` adapter over `LineSampler`; `emulator.attachPhysical(&physical)`; in `loop()` and in `waitLineFree()`, before reading the port: when the check is on, `sampler.drain(extractor, runs)`, `decoder.feed(...)`, `physical.shapes(shapes, millis())`; the scanner feeds `physical` (as `FrameSink`) instead of `emulator`; `physical.poll(millis())` once per loop turn.
- [ ] **Step 2: README**: a "Physical layer check" section: what `physical on` does, the `physical` answer, the two settings and their defaults, that the shape counters are not module verdicts (KittenBot modules are themselves out of the start-data window), the #784 link.
- [ ] **Step 3: Build and full CI** — `make ci`; expected: lint, build (emulator included) and native tests pass.
- [ ] **Step 4 (controller, board): bench.** Flash the V1b, MicroPython on the V1c. Over the emulator's serial: `physical on`, `plug rotary`, then 1,000 `position()` calls from the V1c (one every 10 ms), then `physical`. Expected: `frames` ≈ the number of gets sent, `unmeasured` 0, `lost_samples` 0, `dropped` 0, and `last` within 0.5 µs of the after-#785 column (10 / 24 / 92 / 25 µs). Then `physical off` and `make test-jacdac-emulated` from micropython-steami-lib `main`: 15 passed.
- [ ] **Step 5: Commit** — `test(jacdac): Check the frame shape on the emulator board.`

### Task 6: The scenario in micropython-steami-lib (own branch and PR)

**Files (in a worktree of micropython-steami-lib, branch `test/jacdac-frame-shape`, its own issue):**
- Modify: `tests/runner/jacdac_emulator.py` (keep the `hello` answer as `self.capabilities`, `def physical(self, *args)`)
- Modify: `tests/test_jacdac_emulated_hardware.py` (new scenario)
- Modify: `docs/superpowers/specs/2026-12-18-jacdac-emulator-design.md` (the `physical` rows of the protocol table)
- Test: the mock tests of the client (`tests/test_jacdac_emulator*_mock*.py`, whichever covers `start()`)

**Interfaces:**
- Consumes: the `physical` command and the `hello` capability of Task 4.
- Produces: `JacdacEmulator.capabilities: dict` (the `hello` object, `{}` before `start()` or when the uploaded MicroPython emulator answered it without `physical`), `JacdacEmulator.physical(*args) -> dict` (`self.command("physical " + " ".join(args))`, or `"physical"` alone).

- [ ] **Step 1: Write the failing mock tests**: `start()` against a fake transport answering `OK {"protocol": 1, "impl": "arduino", "physical": true}` sets `capabilities["physical"] is True`; `physical("on")` sends `physical on\n`.
- [ ] **Step 2: Run and see them fail** — `make test` (or `python -m pytest tests/<mock file> -v`).
- [ ] **Step 3: Implement** the client changes.
- [ ] **Step 4: Add `test_frame_shape_of_a_reading_loop_hardware(emu, bridge)`**: skip with `pytest.skip("the emulator does not check the physical layer")` unless `emu.capabilities.get("physical")`; `emu.physical("on")`; the script and the SYNC points of `test_traffic_of_a_reading_loop_is_printed_hardware`; `emu.physical()` at `end`; print the whole answer; `assert r["frames"] > 0`, `r["unmeasured"] == 0`, `r["lost_samples"] == 0`, `r["dropped"] == 0`, `r["would_panic"] == 0`; `emu.physical("off")` in a `finally`.
- [ ] **Step 5: Protocol table**: add the five `physical` rows and the `hello` capability, as in the Arduino spec's table.
- [ ] **Step 6: Run** — `make lint` and the mock tests pass; (controller, board) `make test-jacdac-emulated PORT=<V1c> EMULATOR_PORT=<V1b>`: 16 passed.
- [ ] **Step 7: Commit** — `test(jacdac): Check the frame shape against the Arduino emulator.` (that repo's format: capital letter, final period).
