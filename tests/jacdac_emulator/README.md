# Jacdac module emulator (Arduino)

A firmware for a bench STeaMi that plays the six module kinds of the KittenBot Jacdac kit A on
its Jacdac connector, driven by text commands on the serial port (115200 baud). The STeaMi under
test runs the `lib/jacdac` library against it, with no real module plugged. It is the Arduino twin
of the MicroPython emulator of micropython-steami-lib, and answers the same commands (`hello`
answers `impl: arduino`).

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

From micropython-steami-lib, with the client of
https://github.com/steamicc/micropython-steami-lib/pull/788 or later (it detects
`"impl": "arduino"` in the `hello` answer):

```sh
make test-jacdac-emulated PORT=<tested board> EMULATOR_PORT=<this board>
```

Ctrl-C is ignored by the emulator: after a run the modules stay plugged and keep announcing until
the next `reset` command or a reflash. A large `state` answer blocks the loop while it prints
(same as the MicroPython emulator).

## Limit

The emulator follows the Jacdac specification, not the firmware of the KittenBot modules (their
quirks are in https://github.com/steamicc/micropython-steami-lib/issues/784). A run on real modules stays required before each
release.
