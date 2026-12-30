# Jacdac module emulator (Arduino)

A firmware for a bench STeaMi that plays the six module kinds of the KittenBot Jacdac kit A, the
modules of the kit B and those of the Climate Action Kit (Forward Education), on its Jacdac
connector, driven by text commands on the serial port (115200 baud). The STeaMi under test runs the
`lib/jacdac` library against it, with no real module plugged. It is the Arduino twin of the
MicroPython emulator of micropython-steami-lib, and answers the same commands (`hello` answers
`impl: arduino`).

The kinds of the Climate Action Kit are `moisture` and `solar` (`level <id> <percent>`), `sonar`
(`distance <id> <cm>`, 0 to 1000), `line` (`line <id> <1> <2> <3>`: the light sent back to each spot,
0 to 100), `dial` (the commands of `rotary`), `touch` (those of `keycap`), `lights` (as `ring`) and
`breakout` (the Breakout Board: three servo outputs, then the relay of its pump).
The kind `ph` is the pH Sensor of Forward Education (`ph <id> <value>`, 0 to 14).

The kinds of the kit B are `env` (`climate <id> <celsius> <percent>`), `accelerometer`
(`force <id> <x> <y> <z>` in g, in the axes of the library, and `gesture <id> <name>`), `relay`,
`haptic`, `servo`, `strip`, `power` (`power <id> <status>`: `disallowed`, `powering`, `overload` or
`overprovision`) and `ultrasonic` (as `sonar`). A real Power module is two devices, one per channel:
plug `power` twice for a whole one. `state` gives what a module received: `1:001` of the relay, the
angles `1:002` and `2:002` of the servo, the commands of the haptic, and the `pixels` of the strip
with the number of times it was drawn (`shows`).

`replug <id> cold` plugs a module back after a cut of its supply: it starts again.

`restart <id>` starts a module again where it is: registers and counters as new, restart counter
back at 1, announced at once. `restart <id> <ms>` holds that first announce back `ms` milliseconds,
as a real module that announces some time after it starts: meanwhile the module answers, asleep if
it is a sensor, and tells its events, counted from 1 again. A restart is refused
(`restart not visible yet`) until the module has announced once since its last start: two starts
with no announce in between are one start for the board. A second restart sent before the next
announce (523 ms) makes the module announce the counter 1 twice in a row. `hello` answers
`protocol` 6 from the firmware that takes the delay; before it, `restart` also refused a module
that had not announced a counter above 1. `unplug` during the delay keeps the module silent, and
`replug` makes it announce at once, whatever was left of the delay.

Design: [docs/superpowers/specs/2026-12-18-jacdac-emulator-arduino-design.md](../../docs/superpowers/specs/2026-12-18-jacdac-emulator-arduino-design.md)
(issue [arduino-steami-lib#567](https://github.com/steamicc/arduino-steami-lib/issues/567)).

## Build

```sh
make jacdac-emulator
```

The firmware is `.pio/build-jacdac-emulator/steami/firmware.bin`. `make build` (and so `make ci`)
compiles it too.

## Flash

Copy the `.bin` to the USB volume `STeaMi` of the emulator board, after checking in its
`DETAILS.TXT` that the Unique ID is the one of the emulator board and not the one of the board
under test. Never use `pio upload` on the bench: it picks a board by itself.

## Bench rules

- Ask every live session for its "libre" before touching a board, and wait for each answer.
- Use a Jacdac cable with its 5 V wire cut (the two boards are powered on their own).
- Only the emulator is on the line with the board under test: no real module.
- Give the boards back under the `battery_status` firmware.

## Run the scenario suite

Against the Arduino library of this repository: see
[tests/jacdac_scenarios/README.md](../jacdac_scenarios/README.md).

Against the MicroPython library, from micropython-steami-lib, with the client of
https://github.com/steamicc/micropython-steami-lib/pull/788 or later (it detects
`"impl": "arduino"` in the `hello` answer):

```sh
make test-jacdac-emulated PORT=<tested board> EMULATOR_PORT=<this board>
```

Ctrl-C is ignored by the emulator: after a run the modules stay plugged and keep announcing until
the next `reset` command or a reflash. The answers leave in pieces of 32 characters, only when the
serial buffer has room: the emulated modules keep answering while a large `state` answer (about
2 KB) is printed.

## Physical layer check

`physical on` samples the Jacdac line (PB7) at 4 MHz by DMA and measures every frame the board
under test sends: start pulse, start gap, byte gaps, end gap, end pulse and the gap since the
previous frame. A frame is then accepted or dropped by a model of the receiver of a real module
(USART ready `rx_ready` after the start pulse, a falling edge within `panic_window` after a framing
error would make the module panic), so a frame a real module would not receive never reaches the
emulated modules. `would_panic` only counts the frames that would make a real module panic: the
emulator does not restart its modules. With the check off (the default) the sampler is not
started and frames go straight to the emulator. `reset` turns the check off.

```text
physical                  answer the counters and the last measures, and clear the counters
physical on | off
physical trace            answer the captures of the unmeasured, dropped and garbled frames, and clear them
physical rx_ready <us>    default 10, from 0 to 200
physical panic_window <us>  default 1, from 0 to 20
```

The `physical` answer holds `on`, the two settings (`rx_ready_us`, `panic_window_us`), `frames`,
`unmeasured` (frames delivered without a verdict), `pending` (frames or verdicts received less than
10 ms ago and not counted yet), `sent` (frames sent by the emulator) and `garbled` (those the line did
not carry as they were sent: the tested board was sending at the same time), `lost_samples` (timer requests the DMA did not
serve: it should stay 0), `dropped` with its causes in `drop`, `would_panic`, the counters
`out_of_spec` per measure, `frame_gap_min_us` (the smallest time between the end of a command
frame and the start of the next command frame, `null` when no two of them followed each other),
and `last` with the measures of the last command frame in microseconds. Reading it clears the
counters and `frame_gap_min_us`, not the settings nor `last`.

`out_of_spec.frame_gap` counts the command frames that start less than 200 us after the previous
command frame; real modules ask for more (1 ms, see
https://github.com/steamicc/arduino-steami-lib/issues/656), hence `frame_gap_min_us`.

`physical trace` tells why a frame was delivered without a verdict
(https://github.com/steamicc/arduino-steami-lib/issues/579) or dropped
(https://github.com/steamicc/arduino-steami-lib/issues/832). It answers the first two `captures`
since `physical on`, and counts the next ones in `missed`. `physical off` keeps them, `reset`
clears them. All times are in ticks of 0.25 us, from the start of the first run of the capture:

- `why`: `unmeasured`, `garbled` (`frame` is then the one the emulator sent), or the cause of the drop as in `drop`;
- `frame`: the bytes received by the UART, or only the first four read on the line when the UART gave
  no such frame;
- `runs`: up to 256 runs of the line before the frame was received (before it was measured, for a
  dropped one) and 64 after it, positive when
  the line is high, negative when it is low;
- `held_tick` and `end_tick`: the end of the last run at that moment, and when the capture was made
  (at most 5 ms later, 10 ms for a drop); `open` is the run in progress at the capture;
- `events`: what the decoder did, as `[name, tick, value]`: `start` (a start pulse, its length),
  `ignored` (a long low run without 20 us of high line before it, the high time before),
  `abandoned` (a second long low run too soon after a start pulse, the gap between them) and
  `shape` (a frame measured, its number of bytes) and `sent` (the emulator has a frame to
  send and waits for a free line, its number of bytes);
- `in_frame`: whether the decoder was still inside a frame at the capture.

The `out_of_spec` counters are measures against the windows of the specification, not verdicts on
a module: the KittenBot modules themselves sit outside the start-data window (their gap is 46 us,
the specification says 60 to 89 us), see
https://github.com/steamicc/micropython-steami-lib/issues/784.

The emulator board runs at 64 MHz (its own `SystemClock_Config()`, the clock of
https://github.com/stm32duino/Arduino_Core_STM32/pull/3126): the 4 MHz sampler loses 0.5 to 1 %
of its samples at 32 MHz.
The library is unchanged.

## Limit

The emulator follows the Jacdac specification, with the values read on a real kit A (product ids,
registers and their defaults, announce flags and period, copies of an event, button hold events,
readings sent after a write of `streaming_samples`), not the firmware of the KittenBot modules
(their quirks are in https://github.com/steamicc/micropython-steami-lib/issues/784). A run on
real modules stays required before each release.

The kit B follows the MicroPython emulator, where its modules were read:

- The Env Sensor and the Accelerometer sleep after a power-up or a restart. They wake when the board
  sets their intensity, asks for a reading or for samples, in 175 ms (temperature), 109 ms
  (humidity) and 77 ms (accelerometer). Meanwhile the first gives no reading and the second zeros. A
  sleeping Accelerometer tells no gesture: `gesture` then answers `{"told": false}`.
- The limits of the Servo, 0 and 180 degrees, were read without a servo plugged in: its angle
  register gives 0 after -30, and 180 after 181, 200 or 360.
- The strip only runs the light program `RgbStrip` sends; its registers are the defaults of the
  specification, not read on the module. It draws 255 LEDs at most.
- The Ultrasonic Sensor sleeps too, and wakes in 100 ms: an assumption. The real one goes silent on a
  STeaMi, for a reason still unknown
  (https://github.com/steamicc/micropython-steami-lib/issues/866), and the emulator does not show
  that.
- The shutdown broadcasts of the Power module are not sent.

The delay of `restart <id> <ms>` is the one the test gives, not one read on a module, and nothing
else of a real start is played: no glitch on the line, and a module that answers from the first
millisecond. While it waits to announce, a restarted module is the one of a power-up: the Env
Sensor and the Sonar Sensor asleep have no reading at all (the library gets no answer, not a zero),
the other sensors that sleep answer zeros. A delay of 2 s or more is longer than the time after which the
library forgets a silent module.

The Climate Action Kit has the services, the sleep and the first registers read on the real modules
(https://github.com/steamicc/micropython-steami-lib/issues/883). The Moisture Sensor and the Line
Sensor asleep answer zeros, the Sonar Sensor no reading; the Solar Sensor does not sleep. The Line
Sensor only tells dark or bright: `line` takes any percentage, and gives 100 from 50, else 0. The
100 ms these sensors take to wake are made up. Not played: the jumps of the Sonar Sensor, and the
16.5 m it gave for about half a second after it was plugged in. The pH Sensor was not tried: here it
does not sleep and starts at 0, while the MicroPython emulator makes it sleep, so that the library
meets both.

The copies of an event were read on the Rotary Button and are the same for every module here. Not
measured on the kit: the variant of the Light Sensor (no answer here), and what a module does with
another `streaming_interval` (one reading every 102 ms here, whatever its value). The `0x180` register of the ring (actual brightness) copies its
brightness: the power cap is not modelled.
