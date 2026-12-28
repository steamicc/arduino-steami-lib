# SPDX-License-Identifier: GPL-3.0-or-later
"""Options and session fixtures of the emulated Jacdac scenarios (tests/jacdac_scenarios)."""

from pathlib import Path

import pytest

ROOT = Path(__file__).parents[2]
FIRMWARE = ROOT / ".pio" / "build-jacdac-scenarios" / "steami" / "firmware.bin"


def pytest_addoption(parser):
    parser.addoption("--port", default=None, help="serial port of the tested board")
    parser.addoption(
        "--emulator-port", default=None, help="serial port of the Jacdac emulator board"
    )
    parser.addoption(
        "--no-flash",
        action="store_true",
        help="keep the scenario firmware the tested board already runs",
    )


def pytest_configure(config):
    config.addinivalue_line("markers", "hardware: needs the two boards of the Jacdac bench")


@pytest.fixture(scope="session")
def jacdac_emulator(request):
    """The started Arduino Jacdac emulator (skipped without --emulator-port)."""
    from emulator import JacdacEmulator

    port = request.config.getoption("--emulator-port")
    if not port:
        pytest.skip("needs --emulator-port (the Jacdac emulator board)")
    emulator = JacdacEmulator(port)
    emulator.start()
    yield emulator
    emulator.stop()


@pytest.fixture(scope="session")
def scenario_board(request):
    """The tested board, flashed once with the scenario firmware (skipped without --port)."""
    from board import ScenarioBoard, check_distinct_boards

    port = request.config.getoption("--port")
    if not port:
        pytest.skip("needs --port (the tested board)")
    emulator_port = request.config.getoption("--emulator-port")
    flash = not request.config.getoption("--no-flash")
    if emulator_port:
        check_distinct_boards(port, emulator_port, flash=flash)  # never flash the emulator
    board = ScenarioBoard(port)
    try:
        if flash:
            board.flash(FIRMWARE)
        yield board
    finally:
        board.close()
