# Jacdac

Arduino/C++ client of the Jacdac bus for the modules of the KittenBot Jacdac kit A, plugged into
the Jacdac connector of the STeaMi board. Same API as the MicroPython `jacdac` package of
[micropython-steami-lib](https://github.com/steamicc/micropython-steami-lib/tree/main/lib/jacdac),
in camelCase.

## Hardware

* Jacdac connector of the STeaMi board: one data line, half duplex, 1 Mbaud.
* `JACDAC_DATA_TX` (PB6) and `JACDAC_DATA_RX` (PB7), USART1, tied together on the board: TX is
  open drain at rest.
* STeaMi releases: V1c (tested); V1a and V1b on a best-effort basis.
