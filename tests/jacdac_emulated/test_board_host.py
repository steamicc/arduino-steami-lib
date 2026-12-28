# SPDX-License-Identifier: GPL-3.0-or-later
"""Host tests of the board runner, with a fake serial port and a fake volume (no board)."""

import time

import board as board_module
import pytest
from board import BoardError, ScenarioBoard, check_distinct_boards, find_volume, mount_id
from fakes import FakeSerial

SERIAL = "0670FF3433324B4E43205819"
READY = b'READY {"scenarios":["a","b"]}\r\n'


def make_volume(root, name, unique_id):
    volume = root / name
    volume.mkdir()
    (volume / "DETAILS.TXT").write_text(
        f"# DAPLink Firmware - see https://daplink.io\nUnique ID: {unique_id}\nHIC ID: 97969900\n"
    )
    return volume


class FakeBoard:
    """The scenario firmware: READY after each break, scripted lines after each `run`."""

    def __init__(self, ready=READY, lines=()):
        self.ready = ready
        self.lines = list(lines)
        self.port = FakeSerial(self.on_write, self.on_break)

    def on_break(self, serial):
        serial.incoming += b"Booting\r\n" + self.ready

    def on_write(self, serial, data):
        if data.startswith(b"run "):
            serial.incoming += b"".join(line.encode() + b"\r\n" for line in self.lines)


def make_board(fake, **kw):
    return ScenarioBoard(
        "/dev/fake-board", serial_factory=lambda name: fake.port, serial_number=SERIAL, **kw
    )


@pytest.fixture
def no_break_wait(monkeypatch):
    """Record the sleeps of the runner instead of sleeping (the break lasts 1 s)."""
    slept = []
    monkeypatch.setattr(board_module.time, "sleep", slept.append)
    return slept


def test_find_volume_picks_the_unique_id(tmp_path):
    make_volume(tmp_path, "STEAMI", "0670FF3433324B4E43203744")
    wanted = make_volume(tmp_path, "STEAMI1", SERIAL)
    assert find_volume(SERIAL, [tmp_path]) == wanted


def test_find_volume_refuses_none_and_several(tmp_path):
    make_volume(tmp_path, "STEAMI", "0670FF3433324B4E43203744")
    with pytest.raises(BoardError, match=SERIAL):
        find_volume(SERIAL, [tmp_path])
    make_volume(tmp_path, "STEAMI1", SERIAL)
    make_volume(tmp_path, "STEAMI2", SERIAL)
    with pytest.raises(BoardError, match=SERIAL):
        find_volume(SERIAL, [tmp_path, tmp_path / "missing"])


def test_reset_holds_a_break_of_one_second(no_break_wait):
    fake = FakeBoard()
    assert make_board(fake).reset() == ["a", "b"]
    assert fake.port.breaks == [True, False]
    assert 1 in no_break_wait


def test_reset_ignores_a_ready_printed_before_the_break(no_break_wait):
    fake = FakeBoard(ready=b'READY {"scenarios":["new"]}\r\n')
    fake.port.incoming = b'DONE\r\nREADY {"scenarios":["stale"]}\r\n'
    board = make_board(fake)
    assert board.reset() == ["new"]


def test_reset_without_ready_fails_in_time(no_break_wait):
    fake = FakeBoard(ready=b"")
    began = time.monotonic()
    with pytest.raises(BoardError, match="/dev/fake-board"):
        make_board(fake).reset(timeout=0.2)
    assert time.monotonic() - began < 1.0


def test_run_dispatches_sync_and_returns_result(no_break_wait):
    fake = FakeBoard(lines=["SYNC one", "[STeaMi] x (J01)", "SYNC two", 'RESULT {"a":1}', "DONE"])
    board = make_board(fake)
    called = []
    result, lines = board.run(
        "a", {"one": lambda: called.append("one"), "two": lambda: called.append("two")}
    )
    assert called == ["one", "two"]
    assert result == {"a": 1}
    assert lines == ["SYNC one", "[STeaMi] x (J01)", "SYNC two"]
    assert fake.port.written[-1] == b"run a\n"
    board.run("b", {"one": lambda: None, "two": lambda: None}, arg="ee01")
    assert fake.port.written[-1] == b"run b ee01\n"


def test_run_returns_any_json_result(no_break_wait):
    fake = FakeBoard(lines=["SYNC go", "RESULT [1, 2]", "DONE"])
    result, _ = make_board(fake).run("a", {"go": lambda: None})
    assert result == [1, 2]


def test_run_fails_on_a_missing_handler(no_break_wait):
    fake = FakeBoard(lines=["SYNC one", "RESULT true", "DONE"])
    with pytest.raises(BoardError, match=r"SYNC \['three'\]"):
        make_board(fake).run("a", {"one": lambda: None, "three": lambda: None})


def test_run_refuses_a_scenario_the_firmware_lacks(no_break_wait):
    fake = FakeBoard()
    board = make_board(fake)
    with pytest.raises(BoardError, match="rebuild and flash"):
        board.run("missing")
    assert fake.port.written == []


def test_run_raises_on_err(no_break_wait):
    fake = FakeBoard(lines=["ERR reset first"])
    with pytest.raises(BoardError, match="^reset first$"):
        make_board(fake).run("a")


def test_run_without_done_fails_in_time_with_the_last_lines(no_break_wait):
    fake = FakeBoard(lines=["SYNC one", "still running"])
    began = time.monotonic()
    with pytest.raises(BoardError, match="still running") as error:
        make_board(fake).run("a", {"one": lambda: None}, timeout=0.2)
    assert "/dev/fake-board" in str(error.value)
    assert time.monotonic() - began < 1.0


def test_run_does_not_take_a_stale_result_for_its_own(no_break_wait):
    fake = FakeBoard(lines=['RESULT "fresh"', "DONE"])
    fake.port.incoming = b'RESULT "stale"\r\nDONE\r\n'
    result, _ = make_board(fake).run("a")
    assert result == "fresh"


class MountStates:
    """Mount ids the fake volume goes through, one per call; the last one stays."""

    def __init__(self, *states):
        self.states = list(states)
        self.calls = 0

    def __call__(self, path):
        self.calls += 1
        return self.states[min(self.calls, len(self.states)) - 1]


def make_flash(tmp_path, mounts, ready=READY):
    volume = make_volume(tmp_path, "STEAMI", SERIAL)
    firmware = tmp_path / "firmware.bin"
    firmware.write_bytes(b"\x00\x01firmware")
    fake = FakeBoard(ready=ready)
    board = make_board(fake, volume_finder=lambda serial: volume, mount_reader=mounts)
    return board, fake, volume, firmware


def test_flash_copies_to_the_volume_and_reports_fail_txt(tmp_path, no_break_wait):
    board, fake, volume, firmware = make_flash(tmp_path, MountStates(183, None, 183))
    board.flash(firmware, timeout=1.0)
    assert (volume / "firmware.bin").read_bytes() == b"\x00\x01firmware"
    assert fake.port.breaks == [True, False]  # READY checked after the flash

    (volume / "FAIL.TXT").write_text("The interface firmware FAILED to reset/halt the target MCU")
    board._mount_reader = MountStates(183, None, 183)
    with pytest.raises(BoardError, match="FAILED to reset"):
        board.flash(firmware, timeout=1.0)


def test_flash_waits_for_the_volume_to_go_and_come_back(tmp_path, no_break_wait):
    # Measured on the bench: the volume stays mounted for about 2.5 s after the copy, is gone
    # for about 3.7 s, and comes back with the same mount id (Linux reuses free ids).
    mounts = MountStates(183, 183, 183, 183, None, None, 183)
    board, _, _, firmware = make_flash(tmp_path, mounts)
    board.flash(firmware, timeout=1.0)
    assert mounts.calls >= 7


def test_flash_fails_when_the_volume_never_goes(tmp_path, no_break_wait):
    board, _, _, firmware = make_flash(tmp_path, MountStates(183))
    began = time.monotonic()
    with pytest.raises(BoardError, match="never went away"):
        board.flash(firmware, timeout=0.3)
    assert time.monotonic() - began < 2.0


def test_flash_fails_when_the_volume_never_comes_back(tmp_path, no_break_wait):
    board, _, _, firmware = make_flash(tmp_path, MountStates(183, None))
    with pytest.raises(BoardError, match="did not come back"):
        board.flash(firmware, timeout=0.3)


def test_mount_id_reads_mountinfo(tmp_path):
    mountinfo = tmp_path / "mountinfo"
    mountinfo.write_text(
        "22 1 8:2 / / rw,relatime shared:1 - ext4 /dev/sda2 rw\n"
        "812 30 8:65 / /run/media/me/STeaMi\\040x rw shared:400 - vfat /dev/sde rw\n"
        "813 30 8:81 / /run/media/me/STeaMi2 rw shared:401 - vfat /dev/sdf rw\n"
    )
    assert mount_id("/run/media/me/STeaMi2", mountinfo) == 813
    assert mount_id("/run/media/me/STeaMi x", mountinfo) == 812
    assert mount_id("/run/media/me/STeaMi3", mountinfo) is None


def test_check_distinct_boards_refuses_one_board_twice(tmp_path):
    link = tmp_path / "by-id"
    link.symlink_to("/dev/ttyACM0")
    with pytest.raises(BoardError, match="same board"):
        check_distinct_boards(str(link), "/dev/ttyACM0", serial_number=lambda port: port)
    with pytest.raises(BoardError, match="same board"):
        check_distinct_boards("/dev/ttyACM0", "/dev/ttyACM1", serial_number=lambda port: "x")
    check_distinct_boards("/dev/ttyACM0", "/dev/ttyACM1", serial_number=lambda port: port)


def test_flash_refuses_a_missing_firmware(tmp_path):
    board = make_board(FakeBoard(), volume_finder=lambda serial: tmp_path)
    with pytest.raises(BoardError, match="make jacdac-scenarios"):
        board.flash(tmp_path / "firmware.bin")


def test_reset_drops_a_ready_arriving_while_the_break_holds(no_break_wait):
    fake = FakeBoard(ready=b'READY {"scenarios":["new"]}\r\n')

    def late(serial):  # bytes the DAPLink already had, delivered after the first flush
        serial.incoming += b'READY {"scenarios":["stale"]}\r\n'

    fake.port.on_hold = late
    assert make_board(fake).reset() == ["new"]


def test_a_blocked_write_raises_board_error(no_break_wait):
    fake = FakeBoard()
    board = make_board(fake)
    fake.port.write_error = OSError("Write timeout")
    with pytest.raises(BoardError, match="/dev/fake-board"):
        board.run("a")


def test_close_is_safe_twice(no_break_wait):
    fake = FakeBoard()
    board = make_board(fake)
    board.reset()
    board.close()
    board.close()
    assert fake.port.closed


def test_ready_is_found_after_the_noise_of_the_reset(no_break_wait):
    fake = FakeBoard(ready=b"\x00\xfe" + READY)
    assert make_board(fake).reset() == ["a", "b"]


def test_a_missing_port_raises_board_error():
    def missing(name):
        raise OSError(2, "No such file or directory")

    board = ScenarioBoard("/dev/fake-board", serial_factory=missing, serial_number=SERIAL)
    with pytest.raises(BoardError, match="/dev/fake-board"):
        board.reset()


def test_an_unplugged_port_raises_board_error_and_is_closed(no_break_wait):
    fake = FakeBoard()
    fake.port.read_error = OSError(5, "Input/output error")
    with pytest.raises(BoardError, match="/dev/fake-board"):
        make_board(fake).reset()
    assert fake.port.closed


def test_the_serial_number_is_only_read_to_flash(no_break_wait, monkeypatch):
    def unknown(port):
        raise BoardError(f"no USB serial number found for {port}")

    monkeypatch.setattr(board_module, "usb_serial_number", unknown)
    fake = FakeBoard()
    board = ScenarioBoard("/dev/fake-board", serial_factory=lambda name: fake.port)
    assert board.reset() == ["a", "b"]


class WaitingBoard(FakeBoard):
    """A scenario that prints `WAIT start`, then goes on only when it reads `go`."""

    def __init__(self, first, rest):
        super().__init__(lines=first)
        self.rest = list(rest)
        self.events = []

    def on_write(self, serial, data):
        super().on_write(serial, data)
        if data == b"go\n":
            self.events.append("go")
            serial.incoming += b"".join(line.encode() + b"\r\n" for line in self.rest)


def test_run_answers_go_to_a_wait_once_its_handler_ran(no_break_wait):
    fake = WaitingBoard(["WAIT start"], ["SYNC end", "RESULT 100", "DONE"])
    result, lines = make_board(fake).run(
        "a",
        {"start": lambda: fake.events.append("start"), "end": lambda: fake.events.append("end")},
        timeout=0.5,
    )
    assert fake.events == ["start", "go", "end"]  # the scenario goes on after the handler
    assert result == 100
    assert lines == ["WAIT start", "SYNC end"]


def test_run_answers_go_to_a_wait_without_handler(no_break_wait):
    fake = WaitingBoard(["WAIT start"], ["RESULT true", "DONE"])
    result, _ = make_board(fake).run("a", timeout=0.5)
    assert result is True
    assert fake.events == ["go"]


def test_run_sends_nothing_after_a_sync(no_break_wait):
    fake = FakeBoard(lines=["SYNC start", "RESULT true", "DONE"])
    make_board(fake).run("a", {"start": lambda: None})
    assert fake.port.written == [b"run a\n"]  # only a WAIT is answered


def test_check_distinct_boards_reads_no_serial_number_without_a_flash(tmp_path):
    def unknown(port):
        raise BoardError(f"no USB serial number found for {port}")

    check_distinct_boards("/dev/ttyACM0", "/dev/ttyACM1", serial_number=unknown, flash=False)
    with pytest.raises(BoardError, match="same board"):
        check_distinct_boards("/dev/ttyACM0", "/dev/ttyACM0", serial_number=unknown, flash=False)
