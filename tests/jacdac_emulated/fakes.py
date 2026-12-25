# SPDX-License-Identifier: GPL-3.0-or-later
"""Fake serial ports for the host tests of the emulated Jacdac scenarios."""


class FakeSerial:
    """Scripted pyserial port: every write is handed to a responder.

    The responder is called as `responder(serial, data)` and appends its answer to
    `serial.incoming`. Breaks are recorded in `breaks` as the values given to
    `break_condition`; `on_break(serial)` is called when a break ends, as the DAPLink then
    resets the target.
    """

    def __init__(self, responder=None, on_break=None, on_hold=None):
        self.incoming = b""
        self.written = []
        self.breaks = []
        self.responder = responder or (lambda serial, data: None)
        self.on_break = on_break
        self.on_hold = on_hold  # called when a break starts
        self.write_error = None  # an exception write() raises, as a wedged port would
        self.read_error = None  # an exception a read raises, as an unplugged port would
        self.closed = False
        self._break = False

    @property
    def in_waiting(self):
        if self.read_error is not None:
            raise self.read_error
        return len(self.incoming)

    def read(self, n=1):
        data, self.incoming = self.incoming[:n], self.incoming[n:]
        return data

    def write(self, data):
        if self.write_error is not None:
            raise self.write_error
        self.written.append(bytes(data))
        self.responder(self, bytes(data))
        return len(data)

    def reset_input_buffer(self):
        self.incoming = b""

    @property
    def break_condition(self):
        return self._break

    @break_condition.setter
    def break_condition(self, value):
        ended = self._break and not value
        started = value and not self._break
        self._break = value
        self.breaks.append(value)
        if started and self.on_hold is not None:
            self.on_hold(self)
        if ended and self.on_break is not None:
            self.on_break(self)

    def close(self):
        self.closed = True
