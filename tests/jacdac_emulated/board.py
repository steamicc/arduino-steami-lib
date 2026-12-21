# SPDX-License-Identifier: GPL-3.0-or-later
"""The tested board of the emulated Jacdac scenarios: flash, reset, run one scenario.

The board runs the scenario firmware of tests/jacdac_scenarios (protocol in its README). It is
flashed by a copy onto its own DAPLink volume, found by the Unique ID of DETAILS.TXT, never by
`pio run -t upload`: OpenOCD takes any CMSIS-DAP probe, and a bench has several boards.
"""

import contextlib
import json
import os
import time
from collections import deque
from pathlib import Path

POLL_INTERVAL = 0.002
BREAK_SECONDS = 1  # a shorter break does not reset the target through the DAPLink
REMOUNT_DELAY = 3.0  # seconds before the volume can be back after a copy
RECENT_LINES = 8


class BoardError(Exception):
    """The board is missing, did not answer, or reported an error."""


def usb_serial_number(port):
    """The USB serial number of the serial port `port` (a /dev/serial/by-id link is resolved)."""
    from serial.tools import list_ports

    device = os.path.realpath(port)
    for info in list_ports.comports():
        if os.path.realpath(info.device) == device and info.serial_number:
            return info.serial_number
    raise BoardError(f"no USB serial number found for {port}")


def _default_roots():
    user = os.environ.get("USER", "")
    return [Path("/run/media") / user, Path("/media") / user]


def find_volume(serial_number, roots=None):
    """The mounted DAPLink volume whose DETAILS.TXT holds `Unique ID: <serial_number>`."""
    wanted = f"Unique ID: {serial_number}"
    found = []
    for root in roots if roots is not None else _default_roots():
        with contextlib.suppress(OSError):
            for volume in sorted(Path(root).iterdir()):
                with contextlib.suppress(OSError):
                    details = (volume / "DETAILS.TXT").read_text(errors="replace")
                    if wanted in details.splitlines():
                        found.append(volume)
    if len(found) != 1:
        what = "no" if not found else f"{len(found)}"
        raise BoardError(
            f"{what} DAPLink volume with Unique ID {serial_number} "
            f"({', '.join(map(str, found)) or 'is the board plugged and its volume mounted?'})"
        )
    return found[0]


def _default_serial(port):
    import serial

    return serial.Serial(port, 115200, timeout=0)


class ScenarioBoard:
    """Drives the scenario firmware of a STeaMi over its serial port.

    Args:
        port: serial port of the tested board.
        serial_factory: callable taking the port and returning an object with pyserial's
            `write`, `read`, `in_waiting`, `reset_input_buffer`, `break_condition` and
            `close` (host tests inject a fake one).
        volume_finder: callable taking the USB serial number and returning the volume.
        serial_number: USB serial number of the board, read from the port by default.
        remount_delay: seconds to wait after a copy before looking for the volume again.
    """

    def __init__(
        self,
        port,
        serial_factory=None,
        volume_finder=find_volume,
        serial_number=None,
        remount_delay=REMOUNT_DELAY,
    ):
        self.port = port
        self._factory = serial_factory or _default_serial
        self._volume_finder = volume_finder
        self.serial_number = serial_number or usb_serial_number(port)
        self._remount_delay = remount_delay
        self._serial = None
        self._buffer = b""
        self._recent = deque(maxlen=RECENT_LINES)

    # -- serial port --------------------------------------------------------------

    def _open(self):
        if self._serial is None:
            self._serial = self._factory(self.port)
        return self._serial

    def close(self):
        """Close the port. Safe to call twice."""
        port, self._serial = self._serial, None
        if port is not None:
            with contextlib.suppress(Exception):
                port.close()

    def _read_line(self, deadline):
        """The next complete line without its line end, or None at the deadline."""
        serial = self._open()
        while True:
            if b"\n" in self._buffer:
                raw, self._buffer = self._buffer.split(b"\n", 1)
                line = raw.decode("utf-8", errors="replace").strip("\r\n")
                self._recent.append(line)
                return line
            if time.monotonic() >= deadline:
                return None
            n = serial.in_waiting
            if n > 0:
                self._buffer += serial.read(n)
            else:
                time.sleep(POLL_INTERVAL)

    def _recent_text(self):
        return " | ".join(self._recent) if self._recent else "(none)"

    # -- protocol -----------------------------------------------------------------

    def reset(self, timeout=10.0):
        """Reset the board with a serial break and return the scenario names of READY.

        What was on the line before the break (the end of the previous scenario, a READY of
        an earlier boot) is dropped first, so it is never taken for this boot's lines.
        """
        serial = self._open()
        serial.reset_input_buffer()
        self._buffer = b""
        self._recent.clear()
        serial.break_condition = True
        time.sleep(BREAK_SECONDS)
        serial.break_condition = False
        deadline = time.monotonic() + timeout
        while True:
            line = self._read_line(deadline)
            if line is None:
                raise BoardError(
                    f"{self.port}: no READY within {timeout} s after the reset (is the scenario "
                    f"firmware flashed?); last lines: {self._recent_text()}"
                )
            if line.startswith("READY "):
                try:
                    return list(json.loads(line[6:])["scenarios"])
                except (ValueError, KeyError, TypeError) as err:
                    raise BoardError(f"{self.port}: malformed READY line {line!r}") from err

    def flash(self, firmware, timeout=60.0):
        """Copy `firmware` onto the board's DAPLink volume, then check that it boots."""
        firmware = Path(firmware)
        if not firmware.is_file():
            raise BoardError(f"{firmware} is missing: run make jacdac-scenarios")
        volume = self._volume_finder(self.serial_number)
        self.close()
        target = volume / firmware.name
        with open(firmware, "rb") as source, open(target, "wb") as copy:
            copy.write(source.read())
            copy.flush()
            os.fsync(copy.fileno())
        copied = time.monotonic()
        deadline = copied + timeout
        time.sleep(self._remount_delay)
        volume = self._wait_for_volume(deadline)
        fail = volume / "FAIL.TXT"
        if fail.exists():
            raise BoardError(
                f"the DAPLink of {self.serial_number} refused {firmware.name}: "
                f"{fail.read_text(errors='replace').strip()}"
            )
        self._reopen(deadline)
        self.reset(timeout=max(1.0, deadline - time.monotonic()))

    def _wait_for_volume(self, deadline):
        while True:
            try:
                volume = self._volume_finder(self.serial_number)
                (volume / "DETAILS.TXT").read_text(errors="replace")
                return volume
            except (BoardError, OSError) as err:
                if time.monotonic() >= deadline:
                    raise BoardError(
                        f"the volume of {self.serial_number} did not come back: {err}"
                    ) from err
                time.sleep(0.2)

    def _reopen(self, deadline):
        """Open the port again: the DAPLink re-enumerates after a flash."""
        while True:
            try:
                self._open()
                return
            except Exception as err:  # serial.SerialException is an OSError, but not always
                if time.monotonic() >= deadline:
                    raise BoardError(f"cannot open {self.port} after the flash: {err}") from err
                time.sleep(0.2)

    def run(self, name, on_sync=None, arg=None, timeout=60.0):
        """Run the scenario `name` once after a reset and return `(result, lines)`.

        Each `SYNC <x>` line calls `on_sync[x]()`. `lines` holds every line but RESULT and
        DONE, SYNC lines included. A handler that never ran is an error, as a SYNC the
        scenario forgot would otherwise pass unnoticed.
        """
        on_sync = on_sync or {}
        names = self.reset()
        if name not in names:
            raise BoardError(
                f"the board firmware has no scenario {name}: rebuild and flash, or drop --no-flash"
            )
        command = f"run {name}" + (f" {arg}" if arg else "")
        self._open().write((command + "\n").encode("utf-8"))
        deadline = time.monotonic() + timeout
        lines = []
        seen = set()
        result = None
        while True:
            line = self._read_line(deadline)
            if line is None:
                raise BoardError(
                    f"{self.port}: scenario {name} did not end within {timeout} s; "
                    f"last lines: {self._recent_text()}"
                )
            if line == "DONE":
                break
            if line.startswith("RESULT "):
                try:
                    result = json.loads(line[7:])
                except ValueError as err:
                    raise BoardError(f"malformed RESULT of {name}: {line!r}") from err
                continue
            if line.startswith("ERR "):
                raise BoardError(line[4:])
            lines.append(line)
            if line.startswith("SYNC "):
                key = line[5:]
                if key in on_sync:
                    seen.add(key)
                    on_sync[key]()
        missing = [key for key in on_sync if key not in seen]
        if missing:
            raise BoardError(f"the board never printed SYNC {missing}; lines: {lines}")
        return result, lines
