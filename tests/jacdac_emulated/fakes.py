# SPDX-License-Identifier: GPL-3.0-or-later
"""Fake serial ports for the host tests of the emulated Jacdac scenarios."""


class FakeSerial:
    """Scripted pyserial port: every write is handed to a responder.

    The responder is called as `responder(serial, data)` and appends its answer to
    `serial.incoming`. Breaks are recorded in `breaks` as the values given to
    `break_condition`.
    """

    def __init__(self, responder=None):
        self.incoming = b""
        self.written = []
        self.breaks = []
        self.responder = responder or (lambda serial, data: None)
        self.closed = False
        self._break = False

    @property
    def in_waiting(self):
        return len(self.incoming)

    def read(self, n=1):
        data, self.incoming = self.incoming[:n], self.incoming[n:]
        return data

    def write(self, data):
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
        self._break = value
        self.breaks.append(value)

    def close(self):
        self.closed = True
