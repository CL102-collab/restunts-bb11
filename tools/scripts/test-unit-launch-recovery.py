#!/usr/bin/env python3
"""Exercise UNIT's opening maneuvers and failed stopped handoff in native physics."""

import csv
from pathlib import Path
import subprocess
import sys
import tempfile

from regression_timeouts import scaled_timeout


GRID = 30
TERRAIN = GRID * GRID + 1
START_SOUTH, START_EAST = 1, 180
ROAD_SOUTH, ROAD_EAST = 4, 5
SHARP_BEND, WIDE_BEND = 6, 10
BEND_TILES = 2
RAMP_UP, RAMP_DOWN = 56, 57
DIVIDE, MERGE = 112, 114
DESCENDING_SPIRAL, NORTH, NORTHWEST, WEST = 118, 254, 253, 255
SLOPE_UP, PLATEAU, SLOPE_DOWN = 10, 6, 8
EMPTY = 0
FRAME_RATE = 20
LAP_FRAMES = 100 * FRAME_RATE
OPENING_FRAMES = 90
HANDOFF_TICKS = 32
SETTLE_TICKS = 4
PLAYER_DRIVE_FRAMES = 3 * FRAME_RATE


def layouts(rectangle):
    # Rotate the start onto the first eastbound straight of the fixture.
    base = bytearray(rectangle.read_bytes())
    base[base.index(START_SOUTH)] = ROAD_SOUTH
    # Start just before the two-tile bend. Both cars leave side by side.
    bend = base[:]
    turn = bend.index(SHARP_BEND)
    bend[turn - BEND_TILES * GRID] = START_SOUTH
    bend[turn - GRID:turn - GRID + BEND_TILES] = bytes([NORTH, NORTHWEST])
    bend[turn:turn + BEND_TILES] = bytes([WIDE_BEND, WEST])

    start = base.index(ROAD_EAST)
    base[start] = START_EAST
    entry = start + 1

    gap = base[:]
    gap[entry:entry + 4] = bytes([RAMP_UP, EMPTY, EMPTY, RAMP_DOWN])

    raised = base[:]
    raised[entry:entry + 4] = bytes([DIVIDE, MERGE, RAMP_UP, EMPTY])
    spiral = entry + 4
    raised[spiral:spiral + 2] = bytes([NORTH, NORTHWEST])
    raised[spiral + GRID:spiral + GRID + 2] = bytes([DESCENDING_SPIRAL, WEST])
    strip = bytes([SLOPE_UP, PLATEAU, PLATEAU, SLOPE_DOWN])
    for row in range(GRID):
        offset = TERRAIN + row * GRID + spiral % GRID - 1
        raised[offset:offset + len(strip)] = strip
    return gap, raised, bend


def main():
    native, data, rectangle = (Path(arg).resolve() for arg in sys.argv[1:])
    gap, raised, bend = layouts(rectangle)
    with tempfile.TemporaryDirectory(prefix="unit-launch-") as directory:
        work = Path(directory)

        def race(track, strict=False, grid=False):
            source, trace = work / "TEST.TRK", work / "trace.csv"
            source.write_bytes(track)
            frames = OPENING_FRAMES if strict else LAP_FRAMES
            command = [str(native), "--data-dir", str(data), str(source), "7",
                       "--car", "PMIN", "--manual", "--planner-sync", "--prepare-ms", "0",
                       "--frame-rate", str(FRAME_RATE), "--frames", str(frames),
                       "--verify-replay", "--require-clean", "--require-no-stalls",
                       "--trace", str(trace)]
            command.append("--owoot:on" if strict else "--require-finish")
            if grid:
                command += ["--human", "grid-then-park", "--human-drive-frames",
                            str(PLAYER_DRIVE_FRAMES), "--require-no-contact"]
            result = subprocess.run(command, cwd=work, text=True, capture_output=True,
                                    timeout=scaled_timeout(90))
            assert result.returncode == 0, (command, result.stdout, result.stderr)
            stats = dict(pair.split("=", 1) for pair in result.stdout.split() if "=" in pair)
            with trace.open(newline="") as stream:
                rows = list(csv.DictReader(stream))
            assert len(rows) == int(stats["replay_verified_frames"]) == int(stats["frames"])
            return rows, stats

        # Turning towards the center of the grid too soon drives into
        # the other car. The outer line must still carry through the bend.
        _, stats = race(bend, grid=True)
        assert int(stats["passed_human"]) and not int(stats["traffic_max_blocked_frames"])

        # No run-up for the jump. A lateral retry must clear the ramp, then
        # return to the road and finish without skipping a piece or a penalty.
        rows, stats = race(gap)
        assert int(stats["pilot_failed"]) and int(stats["pilot_accepted"])
        assert any(row["route"] == "2" for row in rows)

        # Strict rules forbid the alternate line. Isolate the start before
        # takeoff and check that a failed search cannot brake indefinitely.
        rows, stats = race(gap, strict=True)
        assert int(stats["pilot_failed"]) and not int(stats["pilot_accepted"])
        held = sum(int(row["planning_hold"]) for row in rows)
        assert 0 < held <= HANDOFF_TICKS + SETTLE_TICKS + 1, held
        assert len(rows) == OPENING_FRAMES and float(rows[-1]["speed"]) > 0

        # The near lane must carry through the merge, then the lower approach
        # must reach the raised exit with every command reproducible.
        rows, _ = race(raised)
        center = float(rows[0]["z"])
        assert max(float(row["z"]) for row in rows if row["route"] == "1") > center
        assert any(row["route"] == "4" and int(row["point"]) > 0 for row in rows)


if __name__ == "__main__":
    main()
