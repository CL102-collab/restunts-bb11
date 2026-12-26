#!/usr/bin/env python3
"""Measure speed relative to grip in human turns, without inspecting validation traces.

Run from the repository root with --binary PATH/TO/genghost --repldump PATH/TO/repldump
--data-dir stunts. Uses only stock cars. The report is written to stdout.
"""

import argparse
import collections
import hashlib
import importlib.util
import json
import math
import os
from pathlib import Path
import statistics
import struct
import tempfile
import zipfile


def script(name):
    spec = importlib.util.spec_from_file_location(name, Path(__file__).with_name(name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


HUMAN = script("analyze-genghost-replays")
BENCH = script("benchmark-genghost")

TRACK_CELLS = 30 * 30
TERRAIN_START = TRACK_CELLS + 1
HOLDOUT = ("0", "1", "2", "3")
FRAME_RATE = 20
MIN_FRAMES = FRAME_RATE // 4
ANGLE_TURN = 1024
MIN_TURN = ANGLE_TURN // 16  # 22.5 degrees over the whole bend
MAX_TILT = ANGLE_TURN // 128
MIN_STEERING = 8  # Same lower bound as the UNIT road speed check
SPEED_SCALE = 256
GRIP_SCALE = 512
ROAD_SURFACES = (1, 2, 3)  # Paved, dirt and ice
HEADER_BYTES = 2
# Extra CARSTATE offsets in the serialized player record (stateio.c).
HEADING_OFFSET = 54
SURFACE_GRIP = 70
PERCENTILES = (50, 65, 75, 90, 95)


def geometry(track):
    """Exclude the skybox and final byte, keeping all road and terrain cells."""
    return hashlib.sha256(track[:TRACK_CELLS] +
                          track[TERRAIN_START:TERRAIN_START + TRACK_CELLS]).hexdigest()


def training_groups(archive):
    groups = collections.defaultdict(list)
    held_out = set()
    for row in HUMAN.inventory(archive):
        if not (row["complete_file"] and row["fps"] == FRAME_RATE and row["opponent"] == 0):
            continue
        track = archive.read(row["replay"])[BENCH.TRACK_OFFSET:BENCH.INPUT_OFFSET]
        key = geometry(track)
        if key.startswith(HOLDOUT):
            held_out.add(key)
        elif row["car"] in HUMAN.STOCK_CARS:
            groups[key].append(row)
    return groups, held_out


def frame(dump, index):
    start = HEADER_BYTES + HUMAN.STATE_SIZE * index + HUMAN.PLAYER

    def read(field):
        offset, fmt = HUMAN.FIELDS[field]
        return struct.unpack_from("<" + fmt, dump, start + offset)[0]

    if abs(read("pitch")) > MAX_TILT or abs(read("roll")) > MAX_TILT:
        return None
    if any(read(f"surface{i}") not in ROAD_SURFACES for i in range(4)):
        return None
    angle = read("steering") + struct.unpack_from("<h", dump, start + HEADING_OFFSET)[0]
    grip = struct.unpack_from("<h", dump, start + SURFACE_GRIP)[0]
    speed = read("speed") / SPEED_SCALE
    if grip <= 0 or speed == 0 or abs(angle) < MIN_STEERING:
        return None
    return read("yaw"), angle, speed / math.sqrt(GRIP_SCALE * grip / abs(angle)), read("sliding")


def turns(dump, finish):
    """Summarize each sustained, same-direction bend once, including the final one."""
    run = []
    for index in range(finish + 1):
        sample = frame(dump, index) if index < finish else None
        if run and (sample is None or sample[1] * run[-1][1] < 0):
            half = ANGLE_TURN // 2
            yaw = (run[-1][0] - run[0][0] + half) % ANGLE_TURN - half
            if len(run) >= MIN_FRAMES and abs(yaw) >= MIN_TURN:
                yield statistics.median(item[2] for item in run), any(item[3] for item in run)
            run.clear()
        if sample is not None:
            run.append(sample)


def summary(values):
    if not values:
        return {"turns": 0}
    cutoffs = (statistics.quantiles(values, n=100, method="inclusive") if len(values) > 1
               else values * 99)
    return {"turns": len(values),
            **{f"p{p}": round(cutoffs[p - 1], 6) for p in PERCENTILES}}


def train(args, archive, source):
    environment = dict(os.environ, SDL_VIDEODRIVER="restunts-invalid-driver",
                       SDL_AUDIODRIVER="restunts-invalid-driver", RESTUNTS_AUDIO_TRACE="")
    groups, held_out = training_groups(archive)
    loads, no_sliding = [], []
    verified = winners = 0
    for key in sorted(groups):
        completed = []
        for row in groups[key]:
            source.write_bytes(archive.read(row["replay"]))
            status, score = BENCH.simulate(args.binary, args.data_dir, source, row["car"],
                                           environment, [])
            if status == 0 and score.get("finished"):
                completed.append((score["total_frames"], row["replay"], score))
        verified += len(completed)
        if not completed:
            continue
        _, name, score = min(completed)
        source.write_bytes(archive.read(name))
        # Confirm both finish and penalties independently. Only the winner supplies telemetry.
        BENCH.independent_playback(args.repldump, args.data_dir, source, score, environment, [])
        winners += 1
        dump = source.with_suffix(".BNI").read_bytes()
        for load, sliding in turns(dump, score["finish_frame"]):
            loads.append(load)
            if not sliding:
                no_sliding.append(load)
    if not loads:
        raise ValueError("No verified training turns. Check the game data, drivers and replay archive.")
    return {"corpus_sha256": hashlib.sha256(args.corpus.read_bytes()).hexdigest(),
            "holdout_geometries": len(held_out), "training_stock_geometries": len(groups),
            "eligible_stock_laps": sum(map(len, groups.values())), "verified_stock_laps": verified,
            "winning_laps": winners, "turn_medians": summary(loads),
            "turn_medians_without_sliding": summary(no_sliding)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--repldump", required=True, type=Path)
    parser.add_argument("--data-dir", type=Path, default=Path("stunts"))
    parser.add_argument("--corpus", type=Path, default=Path("tools/scripts/rpls_golden/replays.zip"))
    args = parser.parse_args()
    args.binary = args.binary.resolve()
    args.repldump = args.repldump.resolve()
    args.data_dir = args.data_dir.resolve()
    with zipfile.ZipFile(args.corpus) as archive, tempfile.TemporaryDirectory(prefix="pace-") as tmp:
        result = train(args, archive, Path(tmp) / "H.RPL")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
