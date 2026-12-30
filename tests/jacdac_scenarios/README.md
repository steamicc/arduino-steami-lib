# Emulated Jacdac scenarios (Arduino library)

The scenarios of the MicroPython emulated suite (`tests/test_jacdac_emulated_hardware.py` of
micropython-steami-lib), run against `lib/jacdac` of this repository: a STeaMi under test faces
the Jacdac module emulator of [tests/jacdac_emulator](../jacdac_emulator/README.md), with nobody
at the bench. Both libraries are held to the same behaviour, and the frames of the Arduino
library meet the physical layer check of the emulator. The firmware holds 30 scenarios: the 29
tests and `line_scan`, the check of the line. Four of them have no MicroPython twin:

- `restarted_ring_is_written_again_without_a_call`, a ring filled once that restarts while the
  sketch calls nothing; its brightness, its current cap and its image must be back 2.5 s later
  (not run on boards yet);

- `frame_shape_under_interrupts`, 300 reads while a timer interrupt of the sketch holds the
  processor 150 µs about every millisecond; no silence may appear between two bytes or before the
  end pulse (https://github.com/steamicc/arduino-steami-lib/issues/655);
- `frames_in_a_row_stay_apart`, 100 times two commands in a row; the second frame may not start
  less than 1 ms after the first (https://github.com/steamicc/arduino-steami-lib/issues/656);
- `servo_angles`, the two limits of the Servo of the kit B.

Those that measure the line, `frame_shape_under_interrupts` and
`frames_in_a_row_stay_apart`, are run again, three times at most, when a frame of the emulator met
one of the tested board (a `COLLISION` line): both frames are lost, as between two real modules
(https://github.com/steamicc/arduino-steami-lib/issues/832). A frame lost without a collision fails
at once.

Four more play a restart as a real module makes it, announced some time after the start or twice
in a row with the same counter (https://github.com/steamicc/arduino-steami-lib/issues/783). Each
one failed on the library before the fix it names. They were written here, not ported from the
MicroPython file:

- `press_before_the_announce_of_a_restart`, a button clicked between its restart and its announce,
  held back 300 ms; the press and the release count
  (https://github.com/steamicc/arduino-steami-lib/pull/775);
- `ring_written_again_after_a_second_restart_with_the_same_counter` and
  `servo_written_again_after_a_second_restart_with_the_same_counter`, a module restarted twice
  350 ms apart, which announces the counter 1 twice; its settings and its image or its angle are
  written again after the second restart too
  (https://github.com/steamicc/arduino-steami-lib/pull/776);
- `ultrasonic_gives_no_zero_before_the_announce_of_a_restart`, the distance read every 100 ms
  while the sensor restarts four times and announces 400 ms later; no reading is 0
  (https://github.com/steamicc/arduino-steami-lib/pull/777).

These four need an emulator firmware that answers `protocol` 6 or more to `hello`
(`restart <id> <ms>`); with an older one they are skipped, with the reason. Their timing rests on
the PC between two commands: when it was too slow for the sequence to happen (the announce left
before the click, the second restart came after the counter 2, no reading was asked before an
announce), the test fails with "scenario not played", which says nothing of the library: run it
again. Each prints the raw numbers it asserts on in a line that starts with `RAW` (`-s`).

Design: [docs/superpowers/specs/2026-12-21-jacdac-emulated-scenarios-design.md](../../docs/superpowers/specs/2026-12-21-jacdac-emulated-scenarios-design.md)
(issue [arduino-steami-lib#575](https://github.com/steamicc/arduino-steami-lib/issues/575)).

Two parts:

- this folder, the **scenario firmware** of the board under test: every scenario body in C++,
  the board script of its MicroPython twin statement for statement;
- [tests/jacdac_emulated](../jacdac_emulated), the **PC side** in pytest: it flashes the
  firmware, drives the emulator and checks each result, line for line like the MicroPython
  file.

## Build

```sh
make jacdac-scenarios
```

The firmware is `.pio/build-jacdac-scenarios/steami/firmware.bin`. `make build` builds it too,
so the CI keeps it compiling.

## Serial protocol

115200 baud, one line per message. One scenario per boot: the PC resets the board with a serial
break of 1 s before each one, so every scenario starts from a fresh library.

| Board → PC | When |
| --- | --- |
| `READY {"scenarios":[...]}` | at boot, with every scenario name |
| `SYNC <x>` | the scenario is ready for the emulator actions `x`, and goes on after a fixed wait |
| `WAIT <x>` | the same, but the scenario goes on only when the PC answers `go` |
| `RESULT <json>` then `DONE` | the scenario ended; the JSON has the shape of the MicroPython `result` |
| `ERR unknown scenario <name>`, `ERR reset first`, `ERR unknown command`, `ERR bad id <arg>` | refused command |
| `ERR no go after WAIT <x>` | the PC did not answer a `WAIT` within 5 s; the scenario ends there |

The PC sends `run <name>` or `run <name> <id>` (the two `faults_mute_*` scenarios take the
module id), and `go` once it has sent the emulator the actions of a `WAIT <x>`: a scenario
that counts every frame (`frames_in_a_row_stay_apart`) cannot rely on a fixed wait when the PC
is busy. Lines of the library (`[STeaMi] … (J01)`) come in between, as on any sketch.

## Run

The bench of [tests/jacdac_emulator](../jacdac_emulator/README.md#bench-rules): two STeaMi
wired Jacdac to Jacdac with the cable whose 5 V wire is cut, nothing else on the line, the
emulator flashed on one of them (`make jacdac-emulator`). Then:

```sh
make test-jacdac-emulated PORT=<tested board> EMULATOR_PORT=<emulator board>
```

The tested board is flashed by a copy onto its own DAPLink volume, found by the Unique ID of its
`DETAILS.TXT` (the USB serial number of `PORT`), never by `pio upload`. To keep the firmware it
already runs:

```sh
.venv/bin/pytest tests/jacdac_emulated/test_jacdac_emulated_hardware.py \
  --port <tested board> --emulator-port <emulator board> -v -s --no-flash
```

A scenario missing from `READY` fails with "rebuild and flash": the board runs an older
firmware. The emulator board is never flashed by the suite: after a change of
`tests/jacdac_emulator`, build it (`make jacdac-emulator`) and copy it onto its board first
([Flash](../jacdac_emulator/README.md#flash)). `make test-jacdac-host` runs the host tests of the
PC side, with no board (`make ci` includes them).

## When a scenario fails

Run the MicroPython suite on the same bench first (same emulator, same cable). If the
MicroPython library passes and the Arduino one fails, it is a bug of the Arduino library: it gets
its own issue, and its fix its own pull request, merged first. If the fix is large, the scenario
is marked `xfail` with the issue link meanwhile. Never shorten a wait or loosen an expected value
to get a green run.

## Limits

Those of the MicroPython suite: the emulator follows the Jacdac specification, not the KittenBot
firmware, and a run on real modules stays required before each release of `lib/jacdac`.
The delay before the announce of a restart is the one the test gives (300 and 400 ms), not one
measured on a module, and only the Ultrasonic Sensor plays the zero of a sensor asleep again: the
emulated Env Sensor does not answer while it sleeps.
