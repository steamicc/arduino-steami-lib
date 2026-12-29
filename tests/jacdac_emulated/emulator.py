# SPDX-License-Identifier: GPL-3.0-or-later
"""PC client of the Arduino Jacdac module emulator (text commands over the USB serial port).

Copied from tests/runner/jacdac_emulator.py of micropython-steami-lib (801b460), Arduino path
only: the emulator is flashed beforehand (tests/jacdac_emulator, make jacdac-emulator), so there
is no upload, no mpremote and no watchdog. The protocol is described in
tests/jacdac_emulator/README.md.
"""

import contextlib
import json
import time
from collections import deque

KEPT_PREFIXES = ("READY ", "OK ", "ERR ")
POLL_INTERVAL = 0.002
# The probe: the leading line end ends whatever a previous user left on the line.
PROBE = b"\nhello\n"
LATE_ANSWER_WAIT = 0.1  # seconds spent dropping a late answer after a timeout
WRITE_TIMEOUT = 2.0  # seconds: a wedged DAPLink must not block a write forever
FLASH_HINT = "flash it with make jacdac-emulator (tests/jacdac_emulator/README.md)"


class EmulatorError(Exception):
    """The emulator answered ERR, did not answer, or is not the Arduino emulator."""


def _default_serial(port):
    import serial

    return serial.Serial(port, 115200, timeout=0, write_timeout=WRITE_TIMEOUT)


class JacdacEmulator:
    """Drives the Arduino Jacdac module emulator over its serial port.

    Args:
        port: serial port of the emulator board.
        serial_factory: callable taking the port and returning an object with pyserial's
            `write`, `read`, `in_waiting` and `close` (host tests inject a fake one).
    """

    def __init__(self, port, serial_factory=None):
        self.port = port
        self._factory = serial_factory or _default_serial
        self._serial = None
        self._buffer = b""
        self._lines = deque()  # kept lines (READY / OK / ERR) not yet consumed
        self._recent = deque(maxlen=8)  # ignored lines, for error messages
        # The `hello` answer: a test skips what the emulator cannot do.
        self.capabilities = {}

    # -- low level ----------------------------------------------------------------

    def _pump(self):
        """Read what is available and sort the complete lines."""
        try:
            n = self._serial.in_waiting
            if n <= 0:
                return False
            self._buffer += self._serial.read(n)
        except OSError as err:  # serial.SerialException is one: the board was unplugged
            self.stop()
            raise EmulatorError(f"{self.port}: the serial port failed: {err}") from err
        while b"\n" in self._buffer:
            raw, self._buffer = self._buffer.split(b"\n", 1)
            line = raw.decode("utf-8", errors="replace").strip("\r\n")
            if line.startswith(KEPT_PREFIXES):
                self._lines.append(line)
            elif line:
                self._recent.append(line)
        return True

    def _next_line(self, prefix, timeout):
        """Return the next kept line, or None on timeout. `prefix` filters the kept ones."""
        deadline = time.monotonic() + timeout
        while True:
            while self._lines:
                line = self._lines.popleft()
                if line.startswith(prefix):
                    return line
                self._recent.append(line)
            if time.monotonic() >= deadline:
                return None
            if not self._pump():
                time.sleep(POLL_INTERVAL)

    def _write(self, data):
        try:
            self._serial.write(data)
        except OSError as err:  # serial.SerialTimeoutException is one
            raise EmulatorError(f"{self.port}: cannot write {data!r}: {err}") from err

    def _recent_text(self):
        return " | ".join(self._recent) if self._recent else "(none)"

    def _purge(self, wait=0.0):
        """Drop the kept lines nobody waits for (late answers), after reading for `wait` s."""
        deadline = time.monotonic() + wait
        while True:
            while self._pump():
                pass
            if time.monotonic() >= deadline:
                break
            time.sleep(POLL_INTERVAL)
        self._recent.extend(self._lines)
        self._lines.clear()

    # -- lifecycle ----------------------------------------------------------------

    def start(self, timeout=2.0):
        """Open the port and check that the Arduino emulator answers `hello`."""
        if self._serial is not None:
            raise EmulatorError("already started")
        self._recent.clear()
        self._buffer = b""
        self._lines.clear()
        self.capabilities = {}
        try:
            self._serial = self._factory(self.port)
        except OSError as err:
            raise EmulatorError(
                f"cannot open {self.port}: {err}; plug in the emulator board and {FLASH_HINT}"
            ) from err
        try:
            self._write(PROBE)
            line = self._next_line("OK ", timeout)
            hello = None
            if line is not None:
                with contextlib.suppress(ValueError):
                    hello = json.loads(line[3:])
            if not isinstance(hello, dict) or hello.get("impl") != "arduino":
                if line is not None:
                    self._recent.append(line)
                raise EmulatorError(
                    f"{self.port} does not answer as the Arduino Jacdac emulator: "
                    f"{FLASH_HINT}; recent lines: {self._recent_text()}"
                )
            self.capabilities = hello
        except BaseException:
            self.stop()
            raise

    def stop(self):
        """Close the port. Safe to call twice."""
        port, self._serial = self._serial, None
        self.capabilities = {}
        if port is not None:
            with contextlib.suppress(Exception):
                port.close()

    # -- commands -----------------------------------------------------------------

    def command(self, line, timeout=1.0):
        """Send one command line and return the decoded JSON of its OK answer.

        A late answer to an earlier command (one that timed out) is dropped before the line is
        written, so it is never taken for this command's answer.
        """
        if self._serial is None:
            raise EmulatorError("not started")
        self._purge()
        self._write((line + "\n").encode("utf-8"))
        answer = self._next_line(("OK ", "ERR "), timeout)
        if answer is None:
            self._purge(LATE_ANSWER_WAIT)
            raise EmulatorError(
                f"no answer to {line!r} within {timeout} s; recent lines: {self._recent_text()}"
            )
        if answer.startswith("ERR "):
            raise EmulatorError(answer[4:])
        try:
            return json.loads(answer[3:])
        except ValueError as err:
            raise EmulatorError(f"malformed answer to {line!r}: {answer!r}") from err

    def reset(self):
        self.command("reset")

    def plug(self, kind, device_id=None):
        suffix = f" {device_id}" if device_id else ""
        return self.command(f"plug {kind}{suffix}")["id"]

    def unplug(self, device_id):
        self.command(f"unplug {device_id}")

    def replug(self, device_id, cold=False):
        """Plug a module back; `cold`: its supply was cut too, so it starts again."""
        self.command(f"replug {device_id}{' cold' if cold else ''}")

    def restart(self, device_id, delay_ms=None):
        """Start a module again; `delay_ms`: its first announce leaves that much later."""
        self.command(f"restart {device_id}" + ("" if delay_ms is None else f" {delay_ms}"))

    def press(self, device_id):
        self.command(f"press {device_id}")

    def release(self, device_id):
        self.command(f"release {device_id}")

    def click(self, device_id, n=1):
        self.command(f"click {device_id} {n}")

    def turn(self, device_id, clicks):
        return self.command(f"turn {device_id} {clicks}")["position"]

    def level(self, device_id, percent):
        self.command(f"level {device_id} {percent}")

    def distance(self, device_id, cm):
        self.command(f"distance {device_id} {cm}")

    def ph(self, device_id, value):
        self.command(f"ph {device_id} {value}")

    def climate(self, device_id, celsius, percent):
        self.command(f"climate {device_id} {celsius} {percent}")

    def force(self, device_id, x, y, z):
        """Forces in g, in the axes of the library; sends no gesture."""
        self.command(f"force {device_id} {x} {y} {z}")

    def gesture(self, device_id, name):
        """Send the event of a gesture; False if the module sleeps and tells nothing."""
        return self.command(f"gesture {device_id} {name}")["told"]

    def power(self, device_id, status):
        self.command(f"power {device_id} {status}")

    def line(self, device_id, one, two, three):
        self.command(f"line {device_id} {one} {two} {three}")

    def magnet(self, device_id, inside):
        self.command(f"magnet {device_id} {'in' if inside else 'out'}")

    def mute(self, device_id, what):
        self.command(f"mute {device_id} {what}")

    def state(self, device_id):
        return self.command(f"state {device_id}")

    def stats(self):
        return self.command("stats")

    def after(self, ms, line):
        self.command(f"after {ms} {line}")

    def physical(self, *args):
        """Control the physical-layer check, or read its counters.

        `physical("on")`, `physical("off")`, `physical("rx_ready", us)` and
        `physical("panic_window", us)` answer `{}`; `physical()` answers the counters and
        clears them.
        """
        return self.command(" ".join(("physical", *map(str, args))))
