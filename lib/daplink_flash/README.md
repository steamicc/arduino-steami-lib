# DAPLink Flash

Arduino driver for the user file that the DAPLink chip of the STeaMi
keeps in its 8 MB external flash (W25Q64). The file shows up on the
STeaMi USB drive under its 8.3 name: a sketch can log data that the
computer then reads as a plain file.

## Hardware

* The STM32F103 DAPLink chip talks to the STM32WB55 over the internal
  I2C bus (address `0x3B`) and drives the external flash. This driver is
  built on [`daplink_bridge`](../daplink_bridge/README.md).
* There is one file. It starts at the beginning of the flash and ends at
  its first `0xFF` byte, so a `0xFF` byte cannot be stored. It holds up
  to 8 384 512 bytes; the last 4 KB of the flash keep its name.
* The USB drive lists the file as it was when the DAPLink chip started:
  unplug the USB cable and the battery, then plug the board back in, to see
  what the sketch wrote. Remounting the drive on the computer is not enough:
  the file keeps its old name and size.
* Reading needs a DAPLink firmware from March 2026 or later (`READ_SECTOR`
  with a 2-byte sector number, steamicc/DAPLink#1). Older firmwares
  answer every read with an error.

## Quick start

```cpp
#include <SteamiBoard.h>
#include <SteamiDaplinkBridge.h>
#include <SteamiDaplinkFlash.h>

SteamiDaplinkBridge bridge(Steami.wire());  // the board's internal I2C bus
SteamiDaplinkFlash flash(bridge);

void setup() {
    Serial.begin(115200);
    if (!flash.begin()) {
        Serial.println("DAPLink bridge not found");
        return;
    }

    flash.setFilename("DATA", "CSV");
    flash.writeLine("temperature,pressure");
    flash.writeLine("23.5,1013.2");

    uint8_t content[256];
    size_t length = flash.read(content, sizeof(content));
    Serial.write(content, length);
}

void loop() {}
```

`clearFlash()` erases the whole file: call it on purpose (a button, a
serial command), not on every start-up. The
[`gated_clear_flash`](examples/gated_clear_flash/gated_clear_flash.ino)
example waits for `ERASE` to be typed in the serial monitor first. It
only erases the file in the external flash: the name and the config zone
(in the internal flash of the DAPLink chip) stay.

## Examples

| Example | What it does | Try it |
|---------|-------------|--------|
| [`data_logger`](examples/data_logger/data_logger.ino) | Print the file, then append a `seconds,light` line every 10 seconds. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/daplink-flash#data_logger) |
| [`flash_info`](examples/flash_info/flash_info.ino) | Print WHO_AM_I, the busy flag, the error register, the config zone support, the file name and its length. Read only. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/daplink-flash#flash_info) |
| [`read_back`](examples/read_back/read_back.ino) | Print the file, then append each line typed in the serial monitor and read it back from the flash to check it. Never erases. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/daplink-flash#read_back) |
| [`gated_clear_flash`](examples/gated_clear_flash/gated_clear_flash.ino) | Print the file name and length, then erase the file only once `ERASE` is typed in the serial monitor. | [▶ Try it](https://wiki.steami.cc/docs/software/arduino/reference/exemples/daplink-flash#gated_clear_flash) |
| [`write_csv`](examples/write_csv/write_csv.ino) | Name the file `DATA.CSV`, erase it, write a header and three fixed rows, then print the file. Erases the file at every start-up. | — |

The sensor log sketch (`daplink-flash/sensor-log`: 200 simulated rows written to
`SENSORS.CSV`, then read back for statistics) is in
[arduino-steami-sample](https://github.com/steamicc/arduino-steami-sample).

Each example is explained, and can be flashed from the browser, on the [STeaMi wiki](https://wiki.steami.cc/docs/software/arduino/reference/exemples/daplink-flash).

### Building an example

```bash
make list-examples DRIVER=daplink_flash
make flash-daplink_flash/flash_info
```

This builds, uploads, and opens the serial monitor at 115200 baud. Swap
`flash-` for `capture-` to reliably capture the first lines printed at boot:

```bash
make capture-daplink_flash/flash_info DURATION=30
```

## API

### Lifecycle

| Method | Description |
|--------|-------------|
| `SteamiDaplinkFlash(SteamiDaplinkBridge& bridge)` | Use the given bridge. |
| `bool begin()` | Check that the DAPLink bridge answers (`SteamiDaplinkBridge::begin()`). |

### Filename

| Method | Description |
|--------|-------------|
| `bool setFilename(const char* name, const char* ext)` | Set the 8.3 name: `name` 1 to 8 characters, `ext` 0 to 3. Lower case is turned into upper case; spaces (except first), control characters and `"*+,./:;<=>?[\]\|` are refused. Only renames: the content stays. Reads the name back and returns `true` if it was stored. |
| `bool getFilename(Filename& filename)` | Fill `filename.name` and `filename.ext` without their padding. `false` if no name was ever set or the bridge did not answer. |

### Writing

| Method | Description |
|--------|-------------|
| `size_t write(const uint8_t* data, size_t length)` | Append bytes to the file, 30 per bridge command. Stops before a `0xFF` byte, when the file is full or when the bridge reports an error (file full, failed flash write), and returns the number of bytes appended: less than `length` means that the rest is not in the file. |
| `size_t write(const char* text)` | Append a NUL-terminated string. |
| `size_t writeLine(const char* text)` | Append `text` and `\n`. Returns the bytes appended, newline included. |
| `bool clearFlash(uint32_t timeoutMs = DAPLINK_FLASH_CLEAR_TIMEOUT_MS)` | Erase the file (the name stays) and check that it is empty. The DAPLink chip erases 64 KB at a time and does nothing else meanwhile: about 0.4 s for a small file, about 20 s for a full flash (typical W25Q64 timings). |

Appending is slow: about 6 to 7 ms per byte (30 bytes every 180 to 210 ms),
whatever the size of the file with DAPLink 2026-12-25.6 or later. Older
releases get slower as the file grows, see [Long files](#long-files).

### Reading

| Method | Description |
|--------|-------------|
| `size_t read(uint8_t* buf, size_t maxLen)` | Copy the file into `buf`, up to `maxLen` bytes. Returns the number of bytes copied: `0` for an empty file, but also when the read fails (older firmware, no answer). To tell them apart, call `readSector(0, buf)`: it returns `false` on a failure, and `buf[0]` is `0xFF` for an empty file. |
| `bool readSector(uint16_t sector, uint8_t* buf)` | Copy the 256 bytes of flash sector `sector` (0 to `DAPLINK_FLASH_MAX_SECTORS - 1`) into `buf`, which must hold 256 bytes. Bytes past the end of the file read `0xFF`. Returns `false`, without asking for the sector, when the DAPLink firmware is too old to read sectors (no config zone, 2024 builds). |

Reading takes about 0.2 s per 256-byte sector.

## Constants

`SteamiDaplinkFlash_const.h` exports the command codes
(`DAPLINK_FLASH_CMD_*`), error bits (`DAPLINK_FLASH_ERROR_*`), sizes
(`DAPLINK_FLASH_SECTOR_SIZE`, `DAPLINK_FLASH_MAX_SECTORS`,
`DAPLINK_FLASH_FILE_SIZE`) and timeouts.

## Firmware limits

* The DAPLink firmware clears the "last command failed" bit of its error
  register as soon as it receives another command, `STATUS` included.
  After each block, `write()` therefore reads the error register several
  times before anything else, so that it also sees a failure of the flash.
  `setFilename()` and `clearFlash()` check their result by reading back.
* The bridge sends 256-byte blocks. STM32duino 2.x reads at most 255
  bytes at once, so `readSector()` and `read()` need STM32duino 3.x (the
  Arduino IDE default, and the PlatformIO env of this repository).

## Long files

Update the DAPLink firmware to release
[2026-12-25.6](https://github.com/steamicc/DAPLink/releases/tag/2026-12-25.6)
or later before a sketch writes or erases a file of more than about 4 KB.

Older releases read the whole file before each append to find its end, and
do not answer during that time. The `Wire` library of the STM32 core gives
up a transaction after 100 ms: the internal I2C bus can then stay blocked,
sensors included, until the power of the board is cut (USB and battery).
This was seen with MicroPython and a shorter timeout than the firmware
needs; it is expected with Arduino from the code, not tested.

With 2026-12-25.6, a sketch appended 24000 bytes on a V1c at a constant
speed, read them back without a difference and erased them in 0.64 s.

## If the bridge stops answering

Once, after a sketch that was writing to the file was replaced by
another one, the DAPLink chip kept acknowledging its I2C address but
refused every command byte: `begin()` returned `false` until the chip
restarted. Restart it without unplugging anything:

1. create an empty file named `START_BL.ACT` on the STeaMi drive: the
   chip restarts as the `MAINTENANCE` drive;
2. create an empty file named `START_IF.ACT` on the `MAINTENANCE` drive:
   the chip restarts as the STeaMi drive.

Unplugging USB is not enough when the battery is connected: it keeps the
DAPLink chip powered.

## Testing

* `make test-native/daplink_flash`: `tests/native/test_daplink_flash/` runs the driver
  against a model of the DAPLink firmware (`FakeDaplinkBridge`).
* `make test-hardware/daplink_flash`: renames, writes and erases the file
  on a real board, after saving it (up to 4 KB) and its name; both are
  written back at the end.

## References

* Firmware: [steamicc/DAPLink](https://github.com/steamicc/DAPLink).
* STeaMi wiki: [W25Q64 hardware page](https://wiki.steami.cc/docs/hardware/main-components/w25q64).
* MicroPython driver: [`daplink_flash`](https://github.com/steamicc/micropython-steami-lib/tree/main/lib/daplink_flash).

## License

GPL-3.0-or-later — see [LICENSE](../../LICENSE).
