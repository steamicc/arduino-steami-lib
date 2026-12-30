# SPDX-License-Identifier: GPL-3.0-or-later
"""Scenarios of lib/jacdac on a STeaMi against the Arduino Jacdac module emulator.

Mirrors tests/test_jacdac_emulated_hardware.py of micropython-steami-lib at 801b460.

Two STeaMi boards are wired Jacdac to Jacdac (see tests/jacdac_emulator/README.md). The
tested board runs the scenario firmware of tests/jacdac_scenarios, built on lib/jacdac: one
C++ body per scenario, the board script of the MicroPython twin statement for statement. The
second board runs the Arduino emulator, which plays the modules of the KittenBot kit A and those of
the Climate Action Kit; the PC drives it with text commands.

Run: make test-jacdac-emulated PORT=<tested board> EMULATOR_PORT=<emulator board>
or: .venv/bin/pytest tests/jacdac_emulated/test_jacdac_emulated_hardware.py --port P
    --emulator-port E -v -s [--no-flash]

The whole file is skipped unless both --port and --emulator-port are given.

Limits (same as the MicroPython suite):

- The emulator follows the Jacdac specification, not the KittenBot firmware. The real modules
  restart under board traffic (micropython-steami-lib#784); the emulator does not.
- These scenarios do NOT replace tests/hardware/test_jacdac: a run on real modules stays
  required before each release of lib/jacdac.
- They check behaviour, not speed: the waits are generous (hundreds of ms).

Handshake: the board is reset (serial break) before each scenario, so every scenario starts
from a fresh library, and its startup time varies. A scenario prints "SYNC <name>" once its
objects are bound and subscribed. The test sends the emulator its actions when it sees that
line (delays between actions go through `after`), and the scenario then waits a fixed time
before it checks. A scenario that counts every frame prints "WAIT <name>" instead and goes on
only when the runner answers "go", sent once the actions are done. A reading made after a
`level` waits more than 50 ms, because a get reuses a reply younger than 50 ms
(micropython-steami-lib#785).
"""

import json
import time

import pytest
from emulator import EmulatorError

LIGHT_LEVEL = 0x17DC9A1C
LED = 0x1609D4F0
BUTTON = 0x1473A263
ROTARY = 0x10FA29C9
POTENTIOMETER = 0x1F274746
MAGNETIC_FIELD_LEVEL = 0x12FE180F

SCRIPT_TIMEOUT = 60  # seconds for one scenario once started; the reset has up to 10 s more
MEASURE_TRIES = 3  # runs of a scenario that measures the line, when frames collide
TOLERANCE = 0.5  # percentage points (slider and light), strength points (magnet)
DELAYED_ANNOUNCE = 6  # protocol of the emulator that takes `restart <id> <ms>`
SAME_COUNTER_MS = 350  # a second restart, before the second announce of the first one (523 ms)
SAME_COUNTER_LATEST = 0.15  # seconds the PC may take to send it: 350 + 150 < 523

pytestmark = pytest.mark.hardware


# -- fixtures and helpers -----------------------------------------------------------------


_LINE_CHECK = {}  # "foreign": ids found on the line, once per session (None: line is clean)


def check_line_is_clean(board):
    """Fail if a module other than the emulator's is on the line (the emulator is empty).

    Run once per session, right after the first `emu.reset()`: scenarios pick the emulated
    modules by id, but a foreign module still changes discovery and the sharing of the ring
    current.
    """
    if "foreign" not in _LINE_CHECK:
        result, _ = run(board, "line_scan")
        _LINE_CHECK["foreign"] = sorted(i for i in result if not i.startswith("ee")) or None
    foreign = _LINE_CHECK["foreign"]
    if foreign:
        pytest.fail(
            f"foreign Jacdac device(s) on the line: {', '.join(foreign)}. Unplug every Jacdac "
            "module except the emulator cable (see tests/jacdac_emulator/README.md)."
        )


@pytest.fixture
def emu(request, jacdac_emulator):
    """The started emulator with nothing plugged; the file needs both ports."""
    if not request.config.getoption("--port"):
        pytest.skip("needs --port (the tested board)")
    jacdac_emulator.reset()
    return jacdac_emulator


@pytest.fixture
def board(request, emu, scenario_board):
    check_line_is_clean(scenario_board)  # the emulator is reset and empty here
    return scenario_board


def run(board, name, on_sync=None, arg=None):
    """Run the scenario `name` on the tested board; call `on_sync[x]()` on each "SYNC <x>".

    Returns (result, lines): the decoded RESULT of the scenario and every line it printed.
    Fails if a handler of `on_sync` never ran: its emulator actions were never sent.
    """
    result, lines = board.run(name, on_sync, arg, timeout=SCRIPT_TIMEOUT)
    for line in lines:
        print(line)
    return result, lines


def restart_after_settling(emu, device_id, plugged_at):
    """Restart a module at least 1 s after its `plug` (two announces).

    The module has then announced a restart counter above 1, so its restart shows a counter
    that went down. An emulator older than protocol 6 refuses the restart until then; one
    retry covers a slow start.
    """
    wait = plugged_at + 1.0 - time.monotonic()
    if wait > 0:
        time.sleep(wait)
    try:
        emu.restart(device_id)
    except EmulatorError:
        time.sleep(0.6)
        emu.restart(device_id)


def register(state, index, reg):
    return state["registers"][f"{index}:{reg:03x}"]


def needs_delayed_announce(emu):
    """Skip unless the emulator takes `restart <id> <ms>` and a restart after one announce."""
    protocol = emu.capabilities.get("protocol", 0)
    if protocol < DELAYED_ANNOUNCE:
        pytest.skip(
            f"the emulator firmware is too old (protocol {protocol}, {DELAYED_ANNOUNCE} "
            "needed): it has no `restart <id> <ms>` to hold back the announce of a restart, and "
            "refuses a second restart with the same counter; rebuild it and flash it on the "
            "emulator board (make jacdac-emulator, tests/jacdac_emulator/README.md)"
        )


def not_played(why):
    """End the test: the bench did not make the sequence the scenario is about."""
    pytest.fail(f"scenario not played: {why}; no verdict on the library, run it again")


def announce_still_to_come(emu, device_id, what):
    """The `state` of a restarted module, taken while its announce is still held back.

    `what`: what had to come before that announce. The emulator gives the last counter it
    announced, 0 from a restart to its announce.
    """
    state = emu.state(device_id)
    if state["restarts"] != 0:
        not_played(
            f"the PC was too slow, the restarted module had announced (counter "
            f"{state['restarts']}) when {what} was checked"
        )
    return state


def restart_twice_with_the_same_counter(emu, device_id):
    """Restart a module, then again 350 ms later; return the seconds the PC lost in between.

    The second restart is timed by the emulator (`after`), before the module announces the
    counter 2: it announces 1 twice in a row. The first `state` clears the log, so the writes
    read later came after the restarts.
    """
    emu.state(device_id)
    began = time.monotonic()
    emu.restart(device_id)
    emu.after(SAME_COUNTER_MS, f"restart {device_id}")
    late = time.monotonic() - began
    if late >= SAME_COUNTER_LATEST:
        not_played(
            f"the PC took {late:.3f} s to send the second restart, which may have come after "
            "the announce of the counter 2"
        )
    return late


def writes_of(state, index):
    """The writes of a `state` answer for one service, as [register, payload]."""
    return [[reg, payload] for i, reg, payload in state["writes"] if i == index]


# -- scenarios ----------------------------------------------------------------------------


def test_discovery_names_the_six_modules_hardware(emu, board):
    ids = {
        kind: emu.plug(kind) for kind in ("keycap", "rotary", "slider", "light", "magnet", "ring")
    }
    result, _ = run(board, "discovery_names_the_six_modules")
    expected_classes = {
        ids["keycap"]: [BUTTON],
        ids["rotary"]: [ROTARY, BUTTON],
        ids["slider"]: [POTENTIOMETER],
        ids["light"]: [LIGHT_LEVEL],
        ids["magnet"]: [MAGNETIC_FIELD_LEVEL],
        ids["ring"]: [LED],
    }
    assert result["classes"] == expected_classes
    expected_names = {
        ids["keycap"]: "Keycap Button",
        ids["rotary"]: "Rotary Button",
        ids["slider"]: "Slider",
        ids["light"]: "Light Sensor",
        ids["magnet"]: "Magnet Sensor",
        ids["ring"]: "RGB Ring",
    }
    assert dict(result["named"]) == expected_names


def test_keycap_press_count_and_hold_hardware(emu, board):
    key = emu.plug("keycap")
    result, _ = run(
        board,
        "keycap_press_count_and_hold",
        {
            "click": lambda: emu.click(key),
            "three": lambda: emu.click(key, 3),
            "hold": lambda: emu.press(key),
            "release": lambda: emu.release(key),
        },
    )
    assert result == {
        "first": True,
        "again": False,
        "three": 3,
        "held": True,
        "early": False,
        "presses": 1,
        "after": False,
        "released": True,
    }


def test_rotary_position_and_push_button_hardware(emu, board):
    knob = emu.plug("rotary")

    def turn():
        emu.turn(knob, 3)
        assert emu.turn(knob, -1) == 2

    result, _ = run(
        board, "rotary_position_and_push_button", {"turn": turn, "click": lambda: emu.click(knob)}
    )
    assert result == {"start": 0, "turned": 2, "presses": 1, "released": True}


def test_slider_and_light_readings_hardware(emu, board):
    slider = emu.plug("slider")
    light = emu.plug("light")

    def first():
        emu.level(slider, 37)
        emu.level(light, 62)

    def second():
        emu.level(slider, 100)
        emu.level(light, 5)

    result, _ = run(board, "slider_and_light_readings", {"first": first, "second": second})
    (slider_1, light_1), (slider_2, light_2) = result
    assert slider_1 == pytest.approx(37, abs=TOLERANCE)
    assert light_1 == pytest.approx(62, abs=TOLERANCE)
    assert slider_2 == pytest.approx(100, abs=TOLERANCE)
    assert light_2 == pytest.approx(5, abs=TOLERANCE)


def test_magnet_events_and_strength_hardware(emu, board):
    magnet = emu.plug("magnet")
    result, _ = run(
        board,
        "magnet_events_and_strength",
        {
            "in": lambda: emu.magnet(magnet, True),
            "out": lambda: emu.magnet(magnet, False),
            "level": lambda: emu.level(magnet, -30),  # the other pole: the library gives |x|
        },
    )
    came, went, other_pole = result
    assert came[:2] == [True, True]
    assert came[2] == pytest.approx(50, abs=TOLERANCE)
    assert went[:2] == [False, False]
    assert went[2] == pytest.approx(0, abs=TOLERANCE)
    assert other_pole == pytest.approx(30, abs=TOLERANCE)


def test_ring_pixels_brightness_and_power_share_hardware(emu, board):
    first = emu.plug("ring")
    second = emu.plug("ring")
    seen = {}

    def one():
        seen["one"] = emu.state(first)

    def two():
        seen["two"] = (emu.state(first), emu.state(second))

    count, _ = run(board, "ring_pixels_brightness_and_power_share", {"one": one, "two": two})
    assert count == 8
    # One ring: 60 mA for it alone, default brightness 26, all pixels blue.
    assert register(seen["one"], 1, 0x002) == "0000ff" * 8
    assert register(seen["one"], 1, 0x001) == "1a"
    assert register(seen["one"], 1, 0x007) == "3c00"
    # Two rings share the 60 mA: 30 each; the second one is green.
    assert register(seen["two"][0], 1, 0x007) == "1e00"
    assert register(seen["two"][1], 1, 0x007) == "1e00"
    assert register(seen["two"][1], 1, 0x001) == "1a"
    assert register(seen["two"][1], 1, 0x002) == "00ff00" * 8
    # The ring is always switched off at the end.
    for ring_id in (first, second):
        assert register(emu.state(ring_id), 1, 0x002) == "00" * 24


def test_restart_between_two_clicks_counts_both_hardware(emu, board):
    key = emu.plug("keycap")
    plugged_at = time.monotonic()
    result, _ = run(
        board,
        "restart_between_two_clicks_counts_both",
        {
            "click one": lambda: emu.click(key),
            "restart": lambda: restart_after_settling(emu, key, plugged_at),
            "click two": lambda: emu.click(key),
        },
    )
    assert result == [1, 1]  # the event counter starts again: the second click is not dropped


def test_restarted_ring_gets_brightness_and_cap_again_hardware(emu, board):
    ring_id = emu.plug("ring")
    plugged_at = time.monotonic()
    seen = {}

    def check():
        seen["state"] = emu.state(ring_id)

    count, _ = run(
        board,
        "restarted_ring_gets_brightness_and_cap_again",
        {
            "restart": lambda: restart_after_settling(emu, ring_id, plugged_at),
            "check": check,
        },
    )
    assert count == 8
    assert register(seen["state"], 1, 0x001) == "1a"  # brightness written again
    assert register(seen["state"], 1, 0x007) == "3c00"  # and the current cap


def test_restarted_ring_is_written_again_without_a_call_hardware(emu, board):
    ring_id = emu.plug("ring")
    plugged_at = time.monotonic()
    seen = {}

    def check():
        seen["state"] = emu.state(ring_id)

    count, _ = run(
        board,
        "restarted_ring_is_written_again_without_a_call",
        {
            "restart": lambda: restart_after_settling(emu, ring_id, plugged_at),
            "check": check,
        },
    )
    assert count == 8
    # The sketch called nothing since the restart: the bus wrote these by itself.
    assert register(seen["state"], 1, 0x001) == "1a"
    assert register(seen["state"], 1, 0x007) == "3c00"
    assert register(seen["state"], 1, 0x002) == "ff0000" * 8


def test_unplug_then_replug_hardware(emu, board):
    sensor_id = emu.plug("light")
    emu.level(sensor_id, 40)
    result, lines = run(
        board,
        "unplug_then_replug",
        {"unplug": lambda: emu.unplug(sensor_id), "replug": lambda: emu.replug(sensor_id)},
    )
    assert result["bound"] is True
    assert result["gone"] is False
    assert result["reading_is_nan"] is True
    assert result["back"] is True
    assert result["level"] == pytest.approx(40, abs=TOLERANCE)
    assert any(line.endswith("not on the Jacdac bus (J01)") for line in lines), lines


def test_two_of_a_kind_get_different_ids_hardware(emu, board):
    low = emu.plug("keycap")
    high = emu.plug("keycap")
    assert low < high  # the library takes the modules in id order
    result, lines = run(board, "two_of_a_kind_get_different_ids")
    assert result == [low, high]
    assert any(line.endswith("(J02)") for line in lines), lines


def test_choose_binds_the_clicked_one_hardware(emu, board):
    emu.plug("keycap")
    clicked = emu.plug("keycap")
    # The sentence of choose() is the sync line: it is printed before the listening starts,
    # so the click goes 600 ms later, on the emulator's clock.
    result, _ = run(
        board,
        "choose_binds_the_clicked_one",
        {"choose": lambda: emu.after(600, f"click {clicked}")},
    )
    assert result == [True, clicked]


def test_faults_mute_get_gives_nan_until_next_announce_hardware(emu, board):
    sensor_id = emu.plug("light")
    emu.level(sensor_id, 40)
    result, _ = run(
        board,
        "faults_mute_get_gives_nan_until_next_announce",
        {
            "mute": lambda: emu.mute(sensor_id, "get"),
            "normal": lambda: emu.mute(sensor_id, "none"),
        },
        arg=sensor_id,
    )
    assert result["normal"] == pytest.approx(40, abs=TOLERANCE)
    assert result["silent_is_nan"] is True
    assert result["marked"] is True
    assert result["unmarked"] is True
    assert result["back"] == pytest.approx(40, abs=TOLERANCE)


def test_faults_mute_ack_makes_set_fail_hardware(emu, board):
    ring_id = emu.plug("ring")
    result, _ = run(
        board,
        "faults_mute_ack_makes_set_fail",
        {
            "mute": lambda: emu.mute(ring_id, "ack"),
            "normal": lambda: emu.mute(ring_id, "none"),
        },
        arg=ring_id,
    )
    assert result == {"failed": False, "marked": True, "again": True}


def test_identify_reaches_the_module_hardware(emu, board):
    key = emu.plug("keycap")
    run(board, "identify_reaches_the_module")
    commands = emu.state(key)["commands"]
    assert [0, 0x81, ""] in commands, commands  # CONTROL service, identify, no payload


def test_climate_action_kit_sensors_hardware(emu, board):
    moisture, solar, sonar = (emu.plug(kind) for kind in ("moisture", "solar", "sonar"))
    emu.level(moisture, 42)
    emu.level(solar, 80)
    emu.distance(sonar, 150)
    result, _ = run(board, "climate_action_kit_sensors")
    assert result == pytest.approx([42, 80, 150], abs=0.01)


def test_ph_sensor_hardware(emu, board):
    emu.ph(emu.plug("ph"), 6.5)
    result, _ = run(board, "ph_sensor")
    assert result == pytest.approx(6.5, abs=0.01)


def test_kit_b_modules_hardware(emu, board):
    kinds = ("power", "env", "accelerometer", "relay", "haptic", "servo", "strip")
    ids = {kind: emu.plug(kind) for kind in kinds}
    emu.climate(ids["env"], 26.5, 85)
    emu.force(ids["accelerometer"], -1, 0.5, 0.25)

    def act():
        assert emu.gesture(ids["accelerometer"], "shake")
        emu.power(ids["power"], "overload")

    result, lines = run(board, "kit_b_modules", {"act": act})
    assert result["climate"] == pytest.approx([26.5, 85], abs=0.01)
    assert result["forces"] == pytest.approx([-1, 0.5, 0.25], abs=0.01)
    assert result["closed"] and result["shake"] and result["overloaded"]
    assert result["status"] == "OVERLOAD"
    assert not [line for line in lines if "J05" in line]
    assert register(emu.state(ids["relay"]), 1, 0x001) == "01"
    assert emu.state(ids["haptic"])["commands"] == [[1, 0x80, "32ff"]]
    servo = emu.state(ids["servo"])
    assert [register(servo, i, 0x002) for i in (1, 2)] == ["00002d00", "00000000"]
    assert [register(servo, i, 0x001) for i in (1, 2)] == ["01", "01"]
    assert emu.state(ids["strip"])["pixels"] == "010203" * 30


def test_ultrasonic_sensor_hardware(emu, board):
    ident = emu.plug("ultrasonic")
    emu.distance(ident, 87.5)
    actions = {
        "unplug": lambda: emu.unplug(ident),
        "replug": lambda: emu.replug(ident, cold=True),
    }
    result, _ = run(board, "ultrasonic_sensor", actions)
    assert result[1] is True
    assert [result[0], result[2]] == pytest.approx([87.5, 87.5], abs=0.01)


def test_servo_angles_hardware(emu, board):
    servo = emu.plug("servo")
    low = {}
    result, _ = run(board, "servo_angles", {"low": lambda: low.update(emu.state(servo))})
    assert result is True
    assert [register(low, i, 0x002) for i in (1, 2)] == ["00002d00", "00000000"]  # -30 gives 0
    assert [register(low, i, 0x001) for i in (1, 2)] == ["01", "01"]
    state = emu.state(servo)
    assert [register(state, i, 0x002) for i in (1, 2)] == ["00002d00", "0000b400"]  # 200: 180


def test_climate_action_kit_other_modules_hardware(emu, board):
    dial, touch, lights, line = (emu.plug(kind) for kind in ("dial", "touch", "lights", "line"))
    emu.line(line, 90, 5, 80)

    def gestures():
        emu.turn(dial, -7)
        emu.click(dial, 2)
        emu.click(touch, 3)

    result, _ = run(board, "climate_action_kit_other_modules", {"gestures": gestures})
    assert result[:3] == [0, True, 8]
    assert result[3] == [100, 0, 100]  # the module tells dark or bright only
    assert result[4:] == [-7, 2, 3, [True, False, True]]
    assert register(emu.state(lights), 1, 0x002) == "010203" * 8


def test_traffic_of_a_reading_loop_is_printed_hardware(emu, board):
    knob = emu.plug("rotary")
    stats = {}
    run(
        board,
        "traffic_of_a_reading_loop_is_printed",
        {"start": emu.stats, "end": lambda: stats.update(emu.stats())},
    )
    # No assertion on the rate: it depends on the fix of micropython-steami-lib#784.
    print(f"Traffic seen by the emulator during 20 position() calls ({knob}): {stats}")
    assert stats.get("gets", 0) > 0, f"the emulator saw no get: {stats}"


def print_trace(emu):
    """Print what the line looked like around the frames without a measure, the dropped and
    the garbled ones, if any (https://github.com/steamicc/arduino-steami-lib/issues/832)."""
    try:
        trace = emu.physical("trace")
    except EmulatorError as err:  # an emulator built before `physical trace`
        print(f"TRACE not available: {err}")
        return
    if trace.get("captures"):
        print(f"TRACE {json.dumps(trace)}")


def measured_run(board, name, emu):
    """Run the scenario `name` with the physical check on; return (result, counters).

    The emulator and the tested board may start a frame within the same few microseconds: both
    frames are then lost, as between two real modules, and no look at the line before sending
    can prevent it (https://github.com/steamicc/arduino-steami-lib/issues/832). The emulator
    counts it in `garbled`; the counters then tell nothing about the library, and the scenario
    is run again, MEASURE_TRIES times at most. A frame lost without a collision is not run
    again: the caller sees it. Nor are lost samples, which can make a sound frame look garbled.
    """
    for attempt in range(1, MEASURE_TRIES + 1):
        answer = {}
        emu.physical("on")
        try:
            result, _ = run(
                board,
                name,
                {"start": emu.physical, "end": lambda a=answer: a.update(emu.physical())},
            )
        finally:
            emu.physical("off")
            print_trace(emu)
        if not answer.get("garbled") or answer.get("lost_samples"):
            return result, answer
        print(f"COLLISION attempt {attempt} of {MEASURE_TRIES}: {json.dumps(answer)}")
    return pytest.fail(
        f"{name}: the frames of the emulator and of the board collided in each of the "
        f"{MEASURE_TRIES} runs: either the board sends without looking at the line, or the "
        f"emulator is too old (make jacdac-emulator): {answer}"
    )


def test_frame_shape_of_a_reading_loop_hardware(emu, board):
    if not emu.capabilities.get("physical"):
        pytest.skip("the emulator does not check the physical layer")
    emu.plug("rotary")
    before = {}
    answer = {}
    emu.physical("on")
    try:
        # Reading clears the counters. "start" reads what came before the loop (reset,
        # startup, first announces): printed, and only `lost_samples` is asserted, a sampler
        # fault whatever the traffic; the other counters of that part are outside the measured
        # reading loop. "end" reads the 20 reads of the loop.
        run(
            board,
            "frame_shape_of_a_reading_loop",
            {
                "start": lambda: before.update(emu.physical()),
                "end": lambda: answer.update(emu.physical()),
            },
        )
    finally:
        emu.physical("off")
        print_trace(emu)
    # The out-of-spec counters and `last` are printed, not asserted, as in the MicroPython
    # suite (micropython-steami-lib#784).
    print(f"PHYSICAL start {json.dumps(before)}")
    print(f"PHYSICAL {json.dumps(answer)}")
    assert before.get("lost_samples") == 0, f"samples lost before the loop: {before}"
    assert answer.get("frames", 0) > 0, f"the emulator measured no frame: {answer}"
    for key in ("unmeasured", "lost_samples", "dropped", "would_panic"):
        assert answer.get(key) == 0, f"{key} is not 0: {answer}"


def test_frame_shape_under_interrupts_hardware(emu, board):
    # Not in the MicroPython suite: 300 reads while a timer interrupt of the sketch holds the
    # processor 150 us about every millisecond. Real modules restart when the line stays idle
    # 60 us between two bytes or before the end pulse, so no interrupt may leave a silence
    # there (https://github.com/steamicc/arduino-steami-lib/issues/655). The emulator counts
    # the silences above the limit of the specification, 80 us: the load of the scenario makes
    # them 150 us long, far above both.
    if not emu.capabilities.get("physical"):
        pytest.skip("the emulator does not check the physical layer")
    emu.plug("rotary")
    interrupts, answer = measured_run(board, "frame_shape_under_interrupts", emu)
    # Printed, not asserted: `start_gap` (the interrupt can still delay the first byte, which
    # the modules bear far better) and `end_pulse` (10 us, the bare break of the USART, when
    # the interrupt runs while the line should be released).
    print(f"PHYSICAL {json.dumps(answer)}")
    assert interrupts > 15000, f"the timer interrupt of the scenario did not run: {interrupts}"
    assert answer.get("frames", 0) >= 300, f"the emulator measured too few frames: {answer}"
    for key in ("unmeasured", "lost_samples", "dropped", "would_panic"):
        assert answer.get(key) == 0, f"{key} is not 0: {answer}"
    late = {key: answer["out_of_spec"][key] for key in ("byte_gap", "end_gap")}
    assert not any(late.values()), f"silences inside the frames: {late}"


def test_frames_in_a_row_stay_apart_hardware(emu, board):
    # Not in the MicroPython suite: 100 times two commands in a row. Real modules restart when
    # a frame starts less than 1 ms after the end of another one
    # (https://github.com/steamicc/arduino-steami-lib/issues/656). The emulator tells the
    # smallest time between two command frames of the board (`frame_gap_min_us`); its counter
    # `out_of_spec.frame_gap` only tells the frames less than 200 us apart.
    if not emu.capabilities.get("physical"):
        pytest.skip("the emulator does not check the physical layer")
    emu.plug("rotary")
    pairs, answer = measured_run(board, "frames_in_a_row_stay_apart", emu)
    print(f"PHYSICAL {json.dumps(answer)}")
    assert answer.get("frames", 0) >= 2 * pairs, f"the emulator measured too few frames: {answer}"
    for key in ("unmeasured", "lost_samples", "dropped", "would_panic"):
        assert answer.get(key) == 0, f"{key} is not 0: {answer}"
    assert answer["out_of_spec"]["frame_gap"] == 0, f"frames too close to each other: {answer}"
    assert "frame_gap_min_us" in answer, "the emulator is too old: build and flash it again"
    smallest = answer["frame_gap_min_us"]
    assert smallest is not None, f"no time measured between two frames: {answer}"
    assert smallest >= 1000, f"two frames less than 1 ms apart: {answer}"


# -- restarts as a real module makes them: announced late, or twice in a row ---------------------
# (https://github.com/steamicc/arduino-steami-lib/issues/783). No MicroPython twin at 801b460.
# Each test prints the raw numbers it asserts on in a line that starts with "RAW" (run with -s).


def test_press_before_the_announce_of_a_restart_hardware(emu, board):
    """One click, then the button restarts, announces 300 ms later and is clicked meanwhile:
    its press and its release are counted 1 and 2 again, as those of the click before. The
    sketch calls nothing for 1.5 s.

    Expected: before 1, after 1, released true, one restart seen by the bus.

    Failed on the library before https://github.com/steamicc/arduino-steami-lib/pull/775
    (v0.108.5): after 0 and released false, the two events were taken for old copies (bench of
    2026-12-29, v0.108.2, same emulator command).
    """
    needs_delayed_announce(emu)
    key = emu.plug("keycap")
    seen = {}

    def restart():
        emu.restart(key, 300)
        emu.click(key)
        time.sleep(0.1)  # the release leaves 50 ms after the press
        seen["announced"] = announce_still_to_come(emu, key, "the click")["restarts"]

    result, _ = run(
        board,
        "press_before_the_announce_of_a_restart",
        {"click": lambda: emu.click(key), "restart": restart},
    )
    print(
        f"RAW presses before {result['before']}, after {result['after']}, released "
        f"{result['released']}; counter announced 0.1 s after the click: {seen['announced']} "
        f"(0: none yet); bus {json.dumps(result['bus'])}"
    )
    if result["before"] != 1:
        not_played(f"the click before the restart was counted {result['before']} times, not 1")
    assert result["bus"]["generation_delta"] == 1, f"restarts seen: {result['bus']}"
    assert {k: result[k] for k in ("after", "released")} == {"after": 1, "released": True}


def test_ring_written_again_after_a_second_restart_with_the_same_counter_hardware(emu, board):
    """A ring lit by fill(), restarted, then restarted again 350 ms later, before its second
    announce: it announces the counter 1 twice. No method of the ring is called; the sketch
    only reads the line every 10 ms (Jacdac.poll()), so the first announce is read at once and
    its replay has ended before the second restart.

    Expected: 3.5 s later the ring has its brightness (1a), its cap (3c00) and its red image
    again, and the bus made the entry of the module twice (generation_delta 2, counters
    [.., 1, 1, ..]).

    Failed on the library before https://github.com/steamicc/arduino-steami-lib/pull/776
    (v0.108.6): generation_delta 1, nothing written after the second restart, the ring kept
    the registers of a power-up (brightness 64, cap 4b00, image all zeros) (bench of
    2026-12-29, v0.108.2, the second restart sent then by `replug <id> cold`).
    """
    needs_delayed_announce(emu)
    ring_id = emu.plug("ring")
    seen = {}

    def restart():
        seen["late"] = restart_twice_with_the_same_counter(emu, ring_id)

    def check():
        seen["state"] = emu.state(ring_id)

    result, _ = run(
        board,
        "ring_written_again_after_a_second_restart_with_the_same_counter",
        {"restart": restart, "check": check},
    )
    state = seen["state"]
    raw = {
        "brightness 1:001": register(state, 1, 0x001),
        "cap 1:007": register(state, 1, 0x007),
        "image 1:002": register(state, 1, 0x002),
        "writes since the first restart": writes_of(state, 1),
        "counter last announced": state["restarts"],
        "bus": result["bus"],
        "second restart sent late by (s)": round(seen["late"], 3),
    }
    print(f"RAW ring after two restarts: {json.dumps(raw)}")
    assert result["count"] == 8
    assert result["bus"]["generation_delta"] == 2, f"restarts seen by the bus: {result['bus']}"
    assert result["bus"]["counters"][1:3] == [1, 1], f"counters read: {result['bus']}"
    assert register(state, 1, 0x001) == "1a"
    assert register(state, 1, 0x007) == "3c00"
    assert register(state, 1, 0x002) == "ff0000" * 8


def test_servo_written_again_after_a_second_restart_with_the_same_counter_hardware(emu, board):
    """A servo output set to 45 degrees, then the two restarts 350 ms apart of the ring test
    (counter 1 twice), the sketch reading the line every 10 ms and calling nothing else.

    Expected: 3.5 s later the output has its angle (00002d00) and is switched on (01), written
    in that order after each restart; generation_delta 2.

    Failed on the library before https://github.com/steamicc/arduino-steami-lib/pull/776
    (v0.108.6): generation_delta 1, the angle and the switch written once, before the second
    restart: the module ended with the angle 00000000 and its output off (00) (bench of
    2026-12-29, v0.108.2, the second restart sent then by `replug <id> cold`).
    """
    needs_delayed_announce(emu)
    servo_id = emu.plug("servo")
    seen = {}

    def restart():
        seen["late"] = restart_twice_with_the_same_counter(emu, servo_id)

    def check():
        seen["state"] = emu.state(servo_id)

    result, _ = run(
        board,
        "servo_written_again_after_a_second_restart_with_the_same_counter",
        {"restart": restart, "check": check},
    )
    state = seen["state"]
    written = writes_of(state, 1)
    raw = {
        "angle 1:002": register(state, 1, 0x002),
        "enabled 1:001": register(state, 1, 0x001),
        "writes since the first restart": written,
        "counter last announced": state["restarts"],
        "bus": result["bus"],
        "second restart sent late by (s)": round(seen["late"], 3),
    }
    print(f"RAW servo after two restarts: {json.dumps(raw)}")
    assert result["bus"]["generation_delta"] == 2, f"restarts seen by the bus: {result['bus']}"
    assert result["bus"]["counters"][1:3] == [1, 1], f"counters read: {result['bus']}"
    assert register(state, 1, 0x002) == "00002d00"  # 45 degrees
    assert register(state, 1, 0x001) == "01"
    assert written[-2:] == [[0x002, "00002d00"], [0x001, "01"]], (
        f"the angle then the output switched on were not the last writes: {written}"
    )


def test_ultrasonic_gives_no_zero_before_the_announce_of_a_restart_hardware(emu, board):
    """The distance read every 100 ms for 9 s; the Ultrasonic Sensor restarts four times, 2 s
    apart, and announces 400 ms later each time: meanwhile it sleeps again and answers 0 to a
    reading, which also wakes it.

    Expected: 0 zeros among the 90 readings, only 87.5 or nan, four restarts seen by the bus.

    Failed on the library before https://github.com/steamicc/arduino-steami-lib/pull/777
    (v0.108.7): 4 zeros, one after each restart (bench of 2026-12-29, v0.108.2, same emulator
    command).

    Not for the temperature: asleep, the emulated Env Sensor has no reading and does not
    answer, so the library gives nan, never 0 (tests/jacdac_emulator/README.md, "Limit").
    """
    needs_delayed_announce(emu)
    sonar = emu.plug("ultrasonic")
    emu.distance(sonar, 87.5)
    asked = []  # registers asked of the module before the announce of each restart

    def restart():
        before = emu.state(sonar)["gets"]
        emu.restart(sonar, 400)
        time.sleep(0.25)
        asked.append(announce_still_to_come(emu, sonar, "the readings")["gets"] - before)

    result, _ = run(
        board, "ultrasonic_gives_no_zero_before_the_announce_of_a_restart", {"restart": restart}
    )
    readings = result["readings"]
    print(
        f"RAW ultrasonic: first {result['first']}, {readings['reads']} readings 100 ms apart: "
        f"{readings['zeros']} zeros, {readings['nans']} nan, others from {readings['low']} to "
        f"{readings['high']}; registers asked before the announce of each restart: {asked}; "
        f"bus {json.dumps(result['bus'])}"
    )
    if len(asked) != 4 or min(asked) < 1:
        not_played(
            "no register of the sensor was asked in the 250 ms after one of the four restarts, "
            f"before its announce: {asked}"
        )
    assert readings["reads"] == 90
    assert readings["zeros"] == 0, f"zeros given: {readings}"
    assert result["first"] == pytest.approx(87.5, abs=0.05)
    assert readings["low"] == pytest.approx(87.5, abs=0.05), readings
    assert readings["high"] == pytest.approx(87.5, abs=0.05), readings
    assert readings["reads"] - readings["nans"] >= 45, f"too few true readings: {readings}"
    assert result["bus"]["generation_delta"] == 4, f"restarts seen: {result['bus']}"
