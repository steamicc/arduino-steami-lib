# Jacdac emulator, physical layer check — design

Issue: https://github.com/steamicc/arduino-steami-lib/issues/573 (step 2b of
https://github.com/steamicc/micropython-steami-lib/issues/786).

## Intent

The Arduino Jacdac emulator (https://github.com/steamicc/arduino-steami-lib/pull/568) reads what
the tested board sends **byte by byte**, through its USART. A real module also depends on the
**shape** of each frame on the line: how long the start break lasts, how long the line waits
before the data, how the data ends. The emulator does not see the shape. A board can therefore
pass the whole scenario suite against the emulator and still send frames that real modules lose.

The bench of https://github.com/steamicc/micropython-steami-lib/issues/784 found such frames. A
V1b sampled the line at 4 MHz while a V1c sent frames:

| | KittenBot module | STeaMi, MicroPython before #785 | STeaMi, MicroPython after #785 |
| --- | --- | --- | --- |
| start break | 11 µs | 10 µs | 10 µs |
| gap before the data | ~46 µs | 85 µs | 24 µs |
| last stop bit → final break | ~0 | 92 µs | 92 µs |
| final break | 12 µs | 36 µs | 25 µs |

The user wants the emulator to do what a module does with such a frame, **reject it**, and to
**count the deviations**, so that the scenario suite can catch them without real modules.

## The two references

**The Jacdac specification** (jacdac-docs, `reference/single-wire-serial.mdx`, "Hardware
requirements" table), in µs:

| | Name | Min | Max |
| --- | --- | --- | --- |
| A | Start pulse | 11 | 15 |
| B | Start-data gap | 60 | 89 |
| C | Data-byte gap | 0 | 80 |
| D | Data-end gap | 0 | 80 |
| E | End pulse | 11 | 15 |
| F | Frame-to-frame gap | 200 | — |

**A module's receiver**: jacdac-c `source/jd_physical.c` with jacdac-stm32x0 `stm32/uart.c`. It
does not time the pulses. It works like this:

1. A falling edge (EXTI) starts the reception: `jd_line_falling()` waits for the line to go back
   high (it gives up after about 1 ms), then enables the USART in receive mode with DMA. The EXTI is
   off from then on.
2. The STM32 USART takes the next falling edge as a start bit. If it is enabled while a byte is
   on the line, it locks onto a wrong edge.
3. The reception ends on a USART error interrupt (`IRQHandler`): the final break is a framing
   error, which is the normal end. A framing error **in the middle** of the data ends it too.
   `uart_disable()` turns the EXTI back on, then `jd_rx_completed()` checks the frame: bytes
   received at least the declared size, CRC, size limits. A frame that fails a check is dropped.
4. 250 µs after the start, if no byte has arrived, the reception times out (dropped). If the
   header has arrived, the deadline becomes `size × 12 + 60` µs later.
5. `jd_line_falling()` calls `JD_PANIC()` if a reception is still active. In step 3,
   `uart_disable()` turns the EXTI back on a moment **before** `jd_rx_completed()` clears the
   "receiving" flag. A falling edge inside that window, which can happen when step 3 came from an
   error in the middle of the data, makes the module panic: in jacdac-stm32x0 that is 60 blinks of
   the red LED (8.4 s), then a reset.

Point 5 is a reading of the code, not a bench result, and the bench of 2026-12-20 rules it out
as the cause of the KittenBot restarts
(https://github.com/steamicc/micropython-steami-lib/issues/784#issuecomment-7889885068): a
restarted module never goes silent for 8 s. The same bench shows that the frame shape does
matter to these modules: with two Sliders read every 10 ms for 45 s, the current MicroPython
frames gave 12 and 14 restarts, frames with the module timing 6 and 7. The emulator **counts**
the would-panic frames of the reference firmware; it does not act on them.

## Goals

- `physical on` turns the check on. The emulator then samples the line, measures each frame the
  tested board sends, and **drops the frames a module's receiver would drop**. A dropped frame
  gets no answer and no ack, as with a real module.
- It counts, for the frames of the tested board:
  - every deviation from windows A to F, measure by measure, accepted frames included;
  - the dropped frames, by reason;
  - the frames that would make a module panic (point 5);
  - the frames it could not measure.
- `physical` reports these counters and the measures of the last frame, over the serial protocol.
- Host tests of the measurement and of the receiver model, on synthetic line recordings.
- Bench: the measurement resolution (0.25 µs) is pinned by the host tests on synthetic recordings;
  on the board the measures of a V1c are reported and compared with the #784 table, with no
  tolerance asserted; the 15 scenarios still pass with the check off.

## Non-goals

- **Restarting the emulated modules** on a frame that would make a module panic. The user chose
  to wait for the cause of #784; this is a later, small step.
- Checking the shape of the frames the emulator itself sends.
- Emulating the KittenBot firmware. As in the rest of the emulator, the reference is the Jacdac
  specification and jacdac-c/jacdac-stm32x0. A run on real modules stays required before each
  release.
- The same check in the MicroPython emulator: MicroPython on the STeaMi cannot time the line at
  this resolution. `physical` answers `ERR unknown command` there, and the client
  reads the capability from `hello`.

## Anti-goals

- Any effect on the emulator when the check is off. The sampler is not even started, so the
  parity bench of step 2 (15/15) stays exactly as it was.
- Accepting a frame silently when its shape could not be measured. Such frames are accepted, so
  that a sampler hiccup does not look like a fault of the tested board, but they are counted as
  `unmeasured`, and the suite requires that count to be 0.
- Changing `lib/jacdac` for the emulator.

## Approaches

- **A. Sample PB7 by DMA from a timer** (chosen by the user). A timer request copies `GPIOB->IDR`
  into a circular buffer at a fixed rate. Nothing to wire. The #784 bench did the same on a V1b.
- **B. A wire from the line to a pin with a timer input capture.** Dropped: a change to the bench
  that every later run would depend on.
- **C. Read the pin in a loop during the frame.** Dropped: it blocks the board for up to 2.5 ms
  per frame, and serial command characters get lost (the problem solved in step 2).

## How it works

```text
PB7 ──► TIM request ──► DMA (circular) ──► sample ring (1 byte per sample, bit 7 = PB7)
                                              │ half / full transfer interrupt
                                              ▼
                                   EdgeExtractor: run lengths (level, duration)
                                              │
                                              ▼
                       LineDecoder: frames = runs between a start pulse and an end pulse
                                              │  one FrameShape per frame
                         ┌────────────────────┴────────────────────┐
                         ▼                                         ▼
          SpecCheck: windows A–F (counters)        ModuleReceiver: what jd_physical + the
                                                   STM32 USART make of the frame
                                                   → accept / drop (reason) / would panic
                                              │
                                              ▼
       verdicts keyed by the frame's first 4 bytes (CRC and size), kept for a few ms
                                              │
USART1 → FrameScanner → frame found ──► look up its verdict ──► accept, or drop and count
```

### Sampling

- **Rate: 4 MHz** (0.25 µs), four samples per bit at 1 Mbaud: enough to decode bytes from the
  samples, which the receiver model needs. A slower rate cannot place a USART start bit.
- **Feasibility comes first.** The core runs at 32 MHz until the next STM32duino release (the
  64 MHz fix, stm32duino/Arduino_Core_STM32#3126, is not released). A DMA request every 8 CPU
  cycles is heavy. The first task of the plan measures it on the board, under load: commands
  arriving on `Serial` at 115200 baud without pause, and Jacdac frames from the tested board at
  the suite's rate (one read every 10 ms). **Pass: not one lost sample over 10 s**, where a lost
  sample is a timer request the DMA did not serve (compare the timer's update count with the
  number of DMA transfers over the same window). One lost sample shifts every later measure.
  If 4 MHz fails, the fallback, in this order, is: run the emulator sketch at 64 MHz with its own
  `SystemClock_Config()`; then 2 MHz with the receiver model reduced to the gap rule (data
  starting before `rx_ready_us` is dropped, no panic count). The 64 MHz sketch is acceptable on
  the emulator board only: it is a test sketch, it does not use the microphone (SAI), and the
  library is not changed. Its `Serial`, USART1 and DMA must be set up for the new clock, and the
  parity bench (15 scenarios, check off) is rerun on it.
- **Resources**: DMA1 channels 1 and 2 belong to the microphone and the Jacdac USART. The sampler
  uses DMA2 channel 1 and TIM2 (designer's call; the builder checks that nothing linked into the
  emulator sketch uses them: it uses neither `Servo` nor `tone()`). `GPIOB->IDR` reflects the pin
  in alternate-function mode, so PB7 can be sampled while USART1 owns it. One byte per sample: a halfword read of `GPIOB->IDR` written as a
  byte keeps bits 0 to 7, and PB7 is bit 7.
- **Ring and work**: 16 KB (4 ms at 4 MHz). The half and full transfer interrupts each hand 8 KB
  to the edge extractor, in the interrupt, at a priority below LPUART1 so `Serial` keeps working.
  Long runs at the same level are skipped a word at a time. The extracted runs go to a queue
  that the main loop drains, so a slow `Serial.println()` in the loop does not lose samples.

### Measures (FrameShape)

- A **start pulse** is a low run longer than 9.5 µs after an idle line (high for at least 20 µs).
  A data byte of 0x00 is low for 9 µs, so it is never taken for a pulse. The STeaMi's 10 µs
  pulse is still found.
- The data are decoded from the samples by an ideal UART that starts on the first falling edge
  after the start pulse (8N1, 1 Mbaud, bits read at their middle).
- The **end pulse** is the first low run after the data that is longer than 9.5 µs, or that
  breaks a stop bit.
- FrameShape holds: A (start pulse), B (end of the pulse → first start bit), the largest C
  (stop bit end → next start bit), D (last stop bit end → end pulse), E (end pulse), F (end of the
  previous end pulse → this start pulse), the decoded bytes, and the frame's start time.
- A frame that has no end pulse within 80 µs of the last byte is still measured, with D marked
  as missing.

### Spec check

One counter per measure (A to F) that falls outside its window. F counts only between two
frames of the tested board. The emulator's own frames (no command flag, as in `stats`) are not
measured.

### Module receiver model (ModuleReceiver)

A pure function of the FrameShape's runs and two settings:

- `rx_ready_us`: time from the end of the start pulse until the module's USART can catch a start
  bit. **Default 10 µs.** In the code, the module is ready a few µs after the pulse ends
  (`uart_wait_high()`, then `uart_start_rx()` and its wait for `REACK`). The bench of #784 shows
  that real KittenBot modules accept the STeaMi's frames with a 24 µs gap: they answer its reads.
  10 µs sits between the two. It is a setting because the real value depends on the module's MCU;
  it can be measured later against a real module.
- The **drop rule and the spec windows are separate on purpose.** A frame can be out of a spec
  window and still accepted: the KittenBot module's own 46 µs gap is out of window B (60 to 89)
  and every module accepts it. The out-of-spec counters use the table; the drop decision uses
  only the receiver model.
- `panic_window_us`: length of the window of point 5. **Default 1 µs** (a rough count of the
  instructions between `exti_enable()` and the flag being cleared on a 48 MHz Cortex-M0). Only a
  counter depends on it.

It replays points 1 to 5 above on the runs, following the code literally: the USART starts at
`rx_ready_us` on the next falling edge, reads bytes, stops at the first framing error. The 250 µs
timer starts at the same point as in the code (when the USART is enabled, so `rx_ready_us` after
the pulse ends), and its test is the code's: the first eight bytes of the receive buffer all zero (two `uint32_t`
words) counts as "no data". The checks of `jd_rx_completed()` follow. The verdict is one of: accepted; dropped, with the reason (`timeout`,
`short`, `crc`, `size`, `uart`); and, separately, `would_panic` when a falling edge falls within
`panic_window_us` after a framing error that was not the end pulse.

### Matching a verdict with the scanner's frame

The existing receive path does not change: USART1 bytes go to `FrameScanner`, which finds whole
frames by CRC. When the check is on, each frame the scanner finds with the command flag is
looked up among the verdicts of the last 10 ms by its first four bytes (CRC and size), as decoded
by the ideal UART. Found: accepted or dropped as the verdict says. Not found: accepted and counted
`unmeasured`.

**The verdict must exist when the scanner asks.** The scanner finds a frame as soon as its last
byte arrives, but the half-ring interrupt may be up to 2 ms away. So:

- the lookup first processes the ring up to the DMA's current write position (read from the
  channel's counter), not only up to the last half;
- if the verdict is still missing (the end pulse is not sampled yet), the frame is **held**, not
  passed to the core, and looked up again on each turn of the loop, for at most 5 ms; then it is
  accepted and counted `unmeasured`.

Holding a frame costs no reply time: the emulator already waits 2 ms of quiet line after the last
byte before it answers (`QUIET_MS`). The ring processing runs both from the interrupt and from
the loop, so it must be guarded against itself (the loop masks the sampler's DMA interrupt while
it processes).

## Control protocol

Additions to the protocol of the MicroPython design
(`docs/superpowers/specs/2026-12-18-jacdac-emulator-design.md` in micropython-steami-lib). The
protocol number stays 1: nothing existing changes.

| Command | Effect | Answer |
| --- | --- | --- |
| `hello` | unchanged, plus a capability | `{"protocol": 1, "impl": "arduino", "physical": true}` |
| `physical on` | start the sampler and the checks; counters cleared | `{}` |
| `physical off` | stop them; frames are accepted again | `{}` |
| `physical rx_ready <us>` | set `rx_ready_us` (0 to 200) | `{}` |
| `physical panic_window <us>` | set `panic_window_us` (0 to 20) | `{}` |
| `physical` | counters since the last `physical`, and the last frame | see below |

```json
{"on": true, "rx_ready_us": 40, "panic_window_us": 1,
 "frames": 120, "unmeasured": 0, "lost_samples": 0, "dropped": 118, "would_panic": 3,
 "drop": {"timeout": 0, "short": 0, "crc": 118, "size": 0, "uart": 0},
 "out_of_spec": {"start_pulse": 120, "start_gap": 120, "byte_gap": 0, "end_gap": 120,
                 "end_pulse": 120, "frame_gap": 0},
 "last": {"start_pulse_us": 10.0, "start_gap_us": 24.25, "byte_gap_us": 0.0,
          "end_gap_us": 92.0, "end_pulse_us": 25.0, "frame_gap_us": 9811.5}}
```

`lost_samples` counts the timer requests the DMA did not serve, found by comparing the samples
written with the CPU cycle counter (DWT) over the same time; it must stay 0, since one lost sample
shifts every later measure. Counters, like those of `stats`, count since the previous `physical` (or since `physical on`):
reading them clears them. The settings and `last` are not cleared. `physical` with the check off
answers the same object with `"on": false` and zero counters. `reset` turns the check off and
puts the settings back to their defaults. A measure missing from the last frame is `null`.

## Scenario suite (micropython-steami-lib, its own PR)

- The PC client reads `physical` from `hello` (absent means not supported).
- One new scenario, `test_frame_shape_hardware`: skipped when the emulator lacks `physical`.
  Otherwise: `physical on`, the traffic of the existing traffic scenario, then `physical`. It
  prints the measures and the out-of-spec counters, and asserts `unmeasured == 0`,
  `lost_samples == 0`, `dropped == 0` and `would_panic == 0`.
- The out-of-spec counters are printed, not asserted: the KittenBot modules themselves are out
  of window B, and the STeaMi is out of A, B, D and E today. Whether to assert some of them is
  decided once #784 has settled what really matters to the modules.
- With the current MicroPython library this scenario is expected to pass (its frames are
  accepted, as real modules accept them), while showing the deviations of the #784 table.
- The protocol table of the MicroPython design gets the `physical` rows.

## Tests

- **Host (native)**: a helper builds a run list from bytes and timings (A to F, gaps between
  bytes, glitches). Cases at least: a spec-perfect frame (accepted, no deviation); the three
  columns of the #784 table (deviations as measured, all three accepted with the default
  `rx_ready_us`; with `rx_ready_us` 30 the 24 µs gap is dropped); a 0x00 payload is not a start pulse; a frame with no end pulse
  (timeout); a long frame (252 bytes) split across two ring halves; the edge extractor on a ring
  that wraps.
- **Bench** (V1b emulator, V1c tested, cable without 5 V): the measures of a MicroPython V1c are
  reported and compared with the #784 table, with no tolerance asserted (the resolution of 0.25 µs
  is pinned by the host tests); `unmeasured` stays 0 over 1,000 frames; the new scenario passes
  with the MicroPython library and prints its deviations; the 15 scenarios with the check off pass
  15/15.

## Designer's calls (after the builder check, open to correction)

- `rx_ready_us` defaults to 10 µs, from the module code and from real modules accepting 24 µs
  gaps; so today no STeaMi frame is dropped for its shape, and the check mostly counts.
- A frame whose verdict is late is held up to 5 ms, then accepted as `unmeasured`.
- Not one lost sample over 10 s is the bar for 4 MHz; the 64 MHz sketch is the first fallback.
- The receiver model follows the module code literally (timer start, zero-bytes test).
- Reading `physical` clears its counters, as `stats` does.
- Ruling R11: the two bench criteria "within 0.5 µs of the #784 table" are reworded as above: that
  table was measured on another MicroPython build, and the tested board itself varies by several µs
  between runs on the same firmware (start gap 27.00 vs 24.25 µs).

## Left to the builder

- The exact split of files (suggested: `LineSampler` for the DMA and the ring, `LineDecoder` for
  the runs and FrameShape, `ModuleReceiver`, all host-testable but the sampler).
- The queue sizes, as long as the bench shows `unmeasured == 0` at the suite's traffic.
- The JSON number format of the measures (quarter µs).
