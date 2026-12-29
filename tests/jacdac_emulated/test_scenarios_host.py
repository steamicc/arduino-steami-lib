# SPDX-License-Identifier: GPL-3.0-or-later
"""Host tests of the helpers of the emulated scenarios, and of their names (no board)."""

import re
from pathlib import Path

import pytest
import test_jacdac_emulated_hardware as suite

HERE = Path(__file__).parent
FIRMWARE_TABLE = HERE.parent / "jacdac_scenarios" / "main.cpp"


class FakeEmulator:
    """The answers of an emulator: `hello` in `capabilities`, then one `state` after another."""

    def __init__(self, protocol=6, states=()):
        self.capabilities = {"protocol": protocol, "impl": "arduino"}
        self.states = list(states)
        self.sent = []

    def state(self, device_id):
        self.sent.append(f"state {device_id}")
        return self.states.pop(0)

    def restart(self, device_id, delay_ms=None):
        self.sent.append(f"restart {device_id}" + ("" if delay_ms is None else f" {delay_ms}"))

    def after(self, ms, line):
        self.sent.append(f"after {ms} {line}")


def test_an_older_emulator_skips_the_delayed_announce_scenarios_and_says_why():
    with pytest.raises(pytest.skip.Exception, match=r"protocol 5.*restart <id> <ms>.*flash"):
        suite.needs_delayed_announce(FakeEmulator(protocol=5))
    with pytest.raises(pytest.skip.Exception, match="protocol 0"):
        suite.needs_delayed_announce(type("Bare", (), {"capabilities": {}})())


def test_an_emulator_with_the_delayed_announce_is_taken():
    suite.needs_delayed_announce(FakeEmulator(protocol=6))
    suite.needs_delayed_announce(FakeEmulator(protocol=7))


def test_an_announce_still_to_come_gives_the_state():
    emu = FakeEmulator(states=[{"restarts": 0, "gets": 7}])
    assert suite.announce_still_to_come(emu, "aa", "the click") == {"restarts": 0, "gets": 7}
    assert emu.sent == ["state aa"]


def test_an_announce_already_sent_is_a_scenario_not_played():
    emu = FakeEmulator(states=[{"restarts": 1, "gets": 7}])
    with pytest.raises(pytest.fail.Exception, match="scenario not played: .*counter 1.*the click"):
        suite.announce_still_to_come(emu, "aa", "the click")


def test_two_restarts_sends_the_second_one_on_the_clock_of_the_emulator():
    emu = FakeEmulator(states=[{"restarts": 4}])
    late = suite.restart_twice_with_the_same_counter(emu, "aa")
    assert emu.sent == ["state aa", "restart aa", "after 350 restart aa"]
    assert 0 <= late < 0.1


def test_a_second_restart_sent_too_late_is_a_scenario_not_played(monkeypatch):
    emu = FakeEmulator(states=[{"restarts": 4}])
    clock = iter([10.0, 10.2])
    monkeypatch.setattr(suite.time, "monotonic", lambda: next(clock))
    with pytest.raises(pytest.fail.Exception, match="scenario not played: .*0.200 s"):
        suite.restart_twice_with_the_same_counter(emu, "aa")


def test_every_scenario_of_the_suite_is_in_the_firmware_and_the_other_way_round():
    table = set(re.findall(r'^    \{"(\w+)", scenario\w+\},$', FIRMWARE_TABLE.read_text(), re.M))
    source = (HERE / "test_jacdac_emulated_hardware.py").read_text()
    asked = set(re.findall(r'run\(\s*board,\s*"(\w+)"', source))
    assert asked == table
    assert len(table) == 30  # README.md of tests/jacdac_scenarios gives this number
