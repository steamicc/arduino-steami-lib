# BLE examples

Bluetooth Low Energy examples for the STeaMi board (STM32WB55). This folder
is not a driver: it only holds example sketches built on the
[STM32duinoBLE](https://github.com/stm32duino/STM32duinoBLE) library.

To send a name and a value from board to board in a few lines, with the
frame of the BLE scenarios, use `SteamiRadio` of the board layer
([`steami_board`](../steami_board/README.md#the-ble-radio), example
[`Radio`](../steami_board/examples/Radio/)).

## Dependency

* **Arduino IDE**: install **STM32duinoBLE** from the Library Manager
  (*Tools › Manage Libraries…*, search for `STM32duinoBLE`).
* **PlatformIO**: nothing to do. `platformio.ini` declares
  `stm32duino/STM32duinoBLE` in `lib_deps` for the `steami` environment.

## Examples

| Example | What it does | Try it |
|---------|--------------|--------|
| [`BleBeacon`](examples/BleBeacon/) | Advertise the board name and a live temperature reading, on every release. Set `BEACON_NAME` to `Beacon_M1`..`Beacon_M3` for the room mapping and trilateration sketches of arduino-steami-sample. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/ble#blebeacon) |
| [`BleRssiProximity`](examples/BleRssiProximity/) | Scan for a named BLE beacon and show a proximity gauge on the serial monitor. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/ble#blerssiproximity) |

The treasure hunt, the room mapper and the trilateration are sketches of
[arduino-steami-sample](https://github.com/steamicc/arduino-steami-sample)
(`activites/ble-hot-cold`, `activites/ble-room-mapper`,
`activites/ble-trilateration`), with their MicroPython twins in
[micropython-steami-sample](https://github.com/steamicc/micropython-steami-sample).

Each example is explained, and can be flashed from the browser, on the [STeaMi wiki](https://wiki.steami.cc/docs/software/arduino/reference/exemples/ble).

### Building an example

```bash
make list-examples DRIVER=ble
make flash-ble/BleBeacon
```

This builds, uploads, and opens the serial monitor at 115200 baud. Swap
`flash-` for `capture-` to reliably capture the first lines printed at boot:

```bash
make capture-ble/BleBeacon DURATION=30
```

## License

GPL-3.0-or-later — see [LICENSE](../../LICENSE).
