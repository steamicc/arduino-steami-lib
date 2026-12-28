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
VOLUME_POLL = 0.05  # seconds: the volume is away for about 3.7 s after a copy
RECENT_LINES = 8
WRITE_TIMEOUT = 2.0  # seconds: a wedged DAPLink must not block a write forever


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


def check_distinct_boards(port, emulator_port, serial_number=usb_serial_number, flash=True):
    """Refuse a tested board that is the emulator board: the flash would erase the emulator.

    Without a flash (`flash` false) only the two paths are compared: no USB serial number is
    read, as nothing can be erased.
    """
    same = os.path.realpath(port) == os.path.realpath(emulator_port)
    if not same and flash:
        same = serial_number(port) == serial_number(emulator_port)
    if same:
        raise BoardError(
            f"--port {port} and --emulator-port {emulator_port} are the same board: "
            "give the tested board and the emulator board"
        )


def mount_id(path, mountinfo="/proc/self/mountinfo"):
    """The mount id of the file system mounted at `path`, or None if nothing is mounted there.

    Only None matters to the flash: after a copy the DAPLink volume goes away for a few
    seconds, then Linux mounts it again, often with the same id (free ids are reused).
    """
    wanted = os.path.normpath(str(path))
    with open(mountinfo, encoding="utf-8", errors="replace") as lines:
        for line in lines:
            fields = line.split()
            if len(fields) > 4:
                point = fields[4]
                for escape, char in (("\\040", " "), ("\\011", "\t"), ("\\134", "\\")):
                    point = point.replace(escape, char)
                if point == wanted:
                    return int(fields[0])
    return None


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

    return serial.Serial(port, 115200, timeout=0, write_timeout=WRITE_TIMEOUT)


class ScenarioBoard:
    """Drives the scenario firmware of a STeaMi over its serial port.

    Args:
        port: serial port of the tested board.
        serial_factory: callable taking the port and returning an object with pyserial's
            `write`, `read`, `in_waiting`, `reset_input_buffer`, `break_condition` and
            `close` (host tests inject a fake one).
        volume_finder: callable taking the USB serial number and returning the volume.
        serial_number: USB serial number of the board, read from the port by default.
        mount_reader: callable taking a volume path and returning its mount id, or None when
            nothing is mounted there.
    """

    def __init__(
        self,
        port,
        serial_factory=None,
        volume_finder=find_volume,
        serial_number=None,
        mount_reader=mount_id,
    ):
        self.port = port
        self._factory = serial_factory or _default_serial
        self._volume_finder = volume_finder
        self._serial_number = serial_number
        self._mount_reader = mount_reader
        self._serial = None
        self._buffer = b""
        self._recent = deque(maxlen=RECENT_LINES)

    @property
    def serial_number(self):
        """The USB serial number of the board, read from the port the first time (to flash)."""
        if self._serial_number is None:
            self._serial_number = usb_serial_number(self.port)
        return self._serial_number

    # -- serial port --------------------------------------------------------------

    def _open(self):
        if self._serial is None:
            try:
                self._serial = self._factory(self.port)
            except OSError as err:  # serial.SerialException is one
                raise BoardError(f"cannot open {self.port}: {err}") from err
        return self._serial

    def close(self):
        """Close the port. Safe to call twice."""
        port, self._serial = self._serial, None
        if port is not None:
            with contextlib.suppress(Exception):
                port.close()

    def _lost(self, err):
        """Close a port that stopped answering (board unplugged) and return the error."""
        self.close()
        return BoardError(f"{self.port}: the serial port failed: {err}")

    def _write(self, text):
        try:
            self._open().write(text.encode("utf-8"))
        except OSError as err:  # serial.SerialTimeoutException is one
            raise BoardError(f"{self.port}: cannot write {text.strip()!r}: {err}") from err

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
            try:
                n = serial.in_waiting
                if n > 0:
                    self._buffer += serial.read(n)
                    continue
            except OSError as err:
                raise self._lost(err) from err
            time.sleep(POLL_INTERVAL)

    def _recent_text(self):
        return " | ".join(self._recent) if self._recent else "(none)"

    # -- protocol -----------------------------------------------------------------

    def reset(self, timeout=10.0):
        """Reset the board with a serial break and return the scenario names of READY.

        What was on the line before the break (the end of the previous scenario, a READY of
        an earlier boot) is dropped while the break holds the target in reset: nothing new can
        come then, so it is never taken for this boot's lines.
        """
        serial = self._open()
        try:
            serial.break_condition = True
            time.sleep(BREAK_SECONDS)
            serial.reset_input_buffer()
            self._buffer = b""
            self._recent.clear()
            serial.break_condition = False
        except OSError as err:
            raise self._lost(err) from err
        deadline = time.monotonic() + timeout
        while True:
            line = self._read_line(deadline)
            if line is None:
                raise BoardError(
                    f"{self.port}: no READY within {timeout} s after the reset (is the scenario "
                    f"firmware flashed?); last lines: {self._recent_text()}"
                )
            at = line.find("READY ")  # the reset may leave noise before it
            if at >= 0:
                try:
                    return list(json.loads(line[at + 6 :])["scenarios"])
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
        deadline = time.monotonic() + timeout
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
        """The volume once the DAPLink served it again after the copy.

        Measured on the bench: the volume stays mounted for about 2.5 s after the copy, is
        gone for about 3.7 s, then comes back, often with the same mount id and path. Only a
        volume seen gone, then back, holds the FAIL.TXT of this copy.
        """
        gone = False
        while True:
            try:
                volume = self._volume_finder(self.serial_number)
                present = self._mount_reader(volume) is not None
            except (BoardError, OSError):
                present = False
            if not present:
                gone = True
            elif gone:
                with contextlib.suppress(OSError):  # refused for a moment while it mounts
                    (volume / "DETAILS.TXT").read_text(errors="replace")
                    return volume
            if time.monotonic() >= deadline:
                what = (
                    "did not come back"
                    if gone
                    else "never went away after the copy (was the file taken as a firmware?)"
                )
                raise BoardError(f"the volume of {self.serial_number} {what}")
            time.sleep(VOLUME_POLL)

    def _reopen(self, deadline):
        """Open the port again, closed during the copy (retried while the USB settles)."""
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

        Each `SYNC <x>` or `WAIT <x>` line calls `on_sync[x]()`. After a `WAIT <x>` the
        scenario stands still until it reads `go`, sent here once the handler returned: what
        the handler did (counters of the emulator cleared) is done before the scenario goes
        on, however busy the PC is. `lines` holds every line but RESULT and DONE, SYNC and
        WAIT lines included. A handler that never ran is an error, as a SYNC the scenario
        forgot would otherwise pass unnoticed.
        """
        on_sync = on_sync or {}
        names = self.reset()
        if name not in names:
            raise BoardError(
                f"the board firmware has no scenario {name}: rebuild and flash, or drop --no-flash"
            )
        command = f"run {name}" + (f" {arg}" if arg else "")
        self._write(command + "\n")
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
            if line.startswith(("SYNC ", "WAIT ")):
                key = line[5:]
                if key in on_sync:
                    seen.add(key)
                    on_sync[key]()
                if line.startswith("WAIT "):
                    self._write("go\n")
        missing = [key for key in on_sync if key not in seen]
        if missing:
            raise BoardError(f"the board never printed SYNC {missing}; lines: {lines}")
        return result, lines
