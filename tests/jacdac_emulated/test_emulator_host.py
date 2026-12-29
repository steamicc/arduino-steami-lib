# SPDX-License-Identifier: GPL-3.0-or-later
"""Host tests of the emulator client, with a fake serial port (no board)."""

import json
import time

import pytest
from emulator import EmulatorError, JacdacEmulator
from fakes import FakeSerial

ARDUINO_HELLO = b'OK {"protocol":5,"impl":"arduino","physical":true}\r\n'


def arduino_responder(serial, data):
    """The flashed emulator: `hello` answers OK, anything else is a known command."""
    for line in data.decode().splitlines():
        if line == "hello":
            serial.incoming += ARDUINO_HELLO
        elif line == "plug keycap":
            serial.incoming += b'OK {"id":"ee01"}\r\n'
        elif line == "bad":
            serial.incoming += b"ERR unknown device\r\n"
        elif line == "slow":
            pass
        elif line:
            serial.incoming += b"OK {}\r\n"


def make_client(responder):
    port = FakeSerial(responder)
    client = JacdacEmulator("/dev/fake-emulator", serial_factory=lambda name: port)
    return client, port


def test_start_accepts_the_arduino_emulator():
    client, port = make_client(arduino_responder)
    client.start()
    assert client.capabilities["physical"] is True
    assert port.written[0] == b"\nhello\n"
    client.stop()


def test_start_refuses_another_emulator():
    def micropython(serial, data):
        if b"hello" in data:
            serial.incoming += b'OK {"protocol":1,"impl":"micropython"}\r\n'

    client, port = make_client(micropython)
    with pytest.raises(EmulatorError, match="make jacdac-emulator"):
        client.start()
    assert port.closed


def test_start_without_answer_fails_in_time():
    client, _ = make_client(lambda serial, data: None)
    began = time.monotonic()
    with pytest.raises(EmulatorError, match="/dev/fake-emulator"):
        client.start(timeout=0.2)
    assert time.monotonic() - began < 1.0


def test_start_ignores_the_lines_before_the_answer():
    def noisy(serial, data):
        serial.incoming += b"Battery: 4157 mV\r\nERR unknown command \x03\x03\r\n" + ARDUINO_HELLO

    client, _ = make_client(noisy)
    client.start()
    assert client.capabilities["impl"] == "arduino"
    client.stop()


def test_command_returns_the_json_of_ok():
    client, port = make_client(arduino_responder)
    client.start()
    assert client.plug("keycap") == "ee01"
    assert port.written[-1] == b"plug keycap\n"
    client.stop()


def test_err_raises_with_its_text():
    client, _ = make_client(arduino_responder)
    client.start()
    with pytest.raises(EmulatorError, match="^unknown device$"):
        client.command("bad")
    client.stop()


def test_malformed_ok_raises_with_the_line():
    def broken(serial, data):
        if b"hello" in data:
            serial.incoming += ARDUINO_HELLO
        else:
            serial.incoming += b"OK {broken\r\n"

    client, _ = make_client(broken)
    client.start()
    with pytest.raises(EmulatorError, match=r"OK \{broken"):
        client.command("stats")
    client.stop()


def test_late_answer_is_not_taken_for_the_next_command():
    client, port = make_client(arduino_responder)
    client.start()
    with pytest.raises(EmulatorError, match="slow"):
        client.command("slow", timeout=0.05)
    port.incoming += b'OK {"late": true}\r\n'  # the answer to "slow", too late
    assert client.plug("keycap") == "ee01"
    client.stop()


def test_command_before_start_raises():
    client, _ = make_client(arduino_responder)
    with pytest.raises(EmulatorError, match="not started"):
        client.command("stats")


def test_stop_is_safe_twice():
    client, port = make_client(arduino_responder)
    client.start()
    client.stop()
    client.stop()
    assert port.closed


EXACT = {
    "reset": {},
    "plug keycap": {"id": "ee01000000000001"},
    "plug keycap 0102030405060708": {"id": "0102030405060708"},
    "unplug aa": {},
    "replug aa": {},
    "replug aa cold": {},
    "restart aa": {},
    "restart aa 300": {},
    "press aa": {},
    "release aa": {},
    "click aa 1": {},
    "click aa 3": {},
    "turn aa -2": {"position": -2},
    "level aa 42.5": {},
    "distance aa 50": {},
    "climate aa 26.5 85": {},
    "force aa -1 0.5 0.25": {},
    "gesture aa shake": {"told": True},
    "power aa overload": {},
    "line aa 90 5 80": {},
    "magnet aa in": {},
    "magnet aa out": {},
    "mute aa ack": {},
    "state aa": {"kind": "keycap"},
    "stats": {"frames": 1},
    "after 300 release aa": {},
    "physical on": {},
    "physical rx_ready 30": {},
    "physical": {"on": True, "frames": 3},
}


def exact_responder(serial, data):
    """Answers only the expected command texts, so a helper that formats badly fails."""
    for line in data.decode().splitlines():
        if line == "hello":
            serial.incoming += ARDUINO_HELLO
        elif line in EXACT:
            serial.incoming += b"OK " + json.dumps(EXACT[line]).encode() + b"\r\n"
        elif line:
            serial.incoming += b"ERR unexpected command " + line.encode() + b"\r\n"


def test_helpers_send_the_exact_command_text():
    client, _ = make_client(exact_responder)
    client.start()
    client.reset()
    assert client.plug("keycap") == "ee01000000000001"
    assert client.plug("keycap", "0102030405060708") == "0102030405060708"
    client.unplug("aa")
    client.replug("aa")
    client.replug("aa", cold=True)
    client.restart("aa")
    client.restart("aa", 300)
    client.press("aa")
    client.release("aa")
    client.click("aa")
    client.click("aa", 3)
    assert client.turn("aa", -2) == -2
    client.level("aa", 42.5)
    client.distance("aa", 50)
    client.climate("aa", 26.5, 85)
    client.force("aa", -1, 0.5, 0.25)
    assert client.gesture("aa", "shake") is True
    client.power("aa", "overload")
    client.line("aa", 90, 5, 80)
    client.magnet("aa", True)
    client.magnet("aa", False)
    client.mute("aa", "ack")
    assert client.state("aa") == {"kind": "keycap"}
    assert client.stats() == {"frames": 1}
    client.after(300, "release aa")
    assert client.physical("on") == {}
    assert client.physical("rx_ready", 30) == {}
    assert client.physical() == {"on": True, "frames": 3}
    client.stop()


def test_a_blocked_write_raises_emulator_error():
    client, port = make_client(arduino_responder)
    client.start()
    port.write_error = OSError("Write timeout")
    with pytest.raises(EmulatorError, match="/dev/fake-emulator"):
        client.command("stats")
    client.stop()


def test_a_missing_port_raises_emulator_error_with_the_flash_hint():
    def missing(name):
        raise OSError(2, "No such file or directory")

    client = JacdacEmulator("/dev/fake-emulator", serial_factory=missing)
    with pytest.raises(EmulatorError, match="make jacdac-emulator"):
        client.start()


def test_an_unplugged_port_raises_emulator_error_and_is_closed():
    client, port = make_client(arduino_responder)
    port.read_error = OSError(5, "Input/output error")
    with pytest.raises(EmulatorError, match="/dev/fake-emulator"):
        client.start()
    assert port.closed
