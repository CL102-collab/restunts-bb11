#!/usr/bin/env python3
"""Compare two builds of UNIT and Genghost on held-out track geometry.

The archive supplies only track layouts and display names. Each race starts
in a fresh process with no saved learning. Wins include finishing against a
DNF. Double DNFs are counted separately from ties on verified scores.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import runpy
import subprocess
import time
import zipfile


HERE = Path(__file__).resolve().parent
GHOST = runpy.run_path(str(HERE / "benchmark-genghost.py"))
TILES = 30 * 30
HOLDOUT = ("0", "1", "2", "3")
FPS = 20
MAX_FRAMES = 12000
OPPONENT = 7
ARMS = ("baseline", "candidate")
MODES = ("unit", "ghost")
ENV = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")


def held_out_tracks(corpus):
    tracks = {}
    with zipfile.ZipFile(corpus) as archive:
        for name in sorted(archive.namelist()):
            if not name.lower().endswith(".rpl"):
                continue
            with archive.open(name) as replay:
                header = replay.read(GHOST["INPUT_OFFSET"])
            if len(header) != GHOST["INPUT_OFFSET"]:
                raise ValueError(f"Truncated track in {name}")
            track = header[GHOST["TRACK_OFFSET"]:]
            # Objects and terrain define a layout. Ignore horizon and padding.
            geometry = track[:TILES] + track[TILES + 1:2 * TILES + 1]
            digest = hashlib.sha256(geometry).hexdigest()
            if digest.startswith(HOLDOUT):
                label = header[13:22].split(b"\0", 1)[0].decode("ascii", "replace")
                tracks.setdefault(digest, (label, track))
    return sorted(tracks.items())


def run(directory, label, command, timeout):
    command = list(map(str, command))
    (directory / f"{label}.json").write_text(json.dumps(command) + "\n")
    started = time.monotonic()
    with (directory / f"{label}.stdout.log").open("w") as stdout, \
            (directory / f"{label}.stderr.log").open("w") as stderr:
        process = subprocess.run(command, cwd=directory, env=ENV, stdout=stdout,
                                 stderr=stderr, timeout=timeout)
    elapsed = round(time.monotonic() - started, 3)
    return process, (directory / f"{label}.stdout.log").read_text(), elapsed


def unit(args, arm, source, directory):
    build = getattr(args, arm)
    command = [build / "test-unit-race", "--data-dir", args.data_dir, source, OPPONENT,
               "--car", args.car, "--manual", "--frame-rate", FPS,
               "--prepare-ms", args.seconds * 1000, "--planner-sync",
               "--frames", args.frames, "--verify-replay"]
    # A stalled driver can spend most of a game tick rechecking its path.
    # Allow at least real-time playback including preparation and verification.
    timeout = args.seconds + args.frames / FPS + 60
    process, stdout, elapsed = run(directory, "race", command, timeout)
    process.check_returncode()
    return unit_score(stdout, elapsed, directory)


def unit_score(stdout, elapsed, directory):
    stats = dict(token.split("=", 1) for line in stdout.splitlines()
                 if line.startswith(("fixed_work=", "opponent=", "replay_verified_frames="))
                 for token in line.split())
    frames = int(stats["frames"])
    penalty = int(stats["penalty_frames"])
    if (int(stats["opponent"]) != OPPONENT or int(stats["frame_rate"]) != FPS
            or int(stats["replay_verified_frames"]) != frames):
        raise ValueError(f"Invalid UNIT replay verification in {directory}")
    return {"elapsed_seconds": elapsed, "frames": frames, "penalty_frames": penalty,
            "prepared_lap": stats["preparation_ready"] == "1",
            "longest_stop_seconds": int(stats["max_stall_frames"]) / FPS,
            "total_frames": frames + penalty if stats["finished"] == "1" else None}


def ghost(args, arm, source, directory):
    build = getattr(args, arm)
    strategy = args.baseline_strategy if arm == "baseline" else args.strategy
    replay = directory / "GHOST.RPL"
    base = [build / "genghost", "--data-dir", args.data_dir]
    budget = (["--evaluations", args.evaluations] if args.evaluations is not None
              else ["--seconds", args.seconds])
    command = base + [source, args.car, "--strategy", strategy, "--cores", 1, "--seed", 1,
                      *budget, "--output", replay]
    timeout = None if args.evaluations is not None else args.seconds + 120
    process, _, elapsed = run(directory, "search", command, timeout)
    if process.returncode == 2 and not replay.exists():
        return {"elapsed_seconds": elapsed, "total_frames": None}
    process.check_returncode()
    verify, stdout, _ = run(directory, "verify", base + [replay, args.car, "--verify"], 60)
    verify.check_returncode()
    score = json.loads(stdout)
    report = json.loads(replay.with_suffix(".RPL.json").read_text())
    fields = ("finish_frame", "penalty_frames", "total_frames")
    if (args.evaluations is not None and report["evaluations"] != args.evaluations):
        raise ValueError(f"Unexpected evaluation count in {directory}")
    if (not score["finished"] or score["frames_per_second"] != FPS
            or report["strategy"] != strategy or any(score[k] != report[k] for k in fields)):
        raise ValueError(f"Invalid Genghost replay verification in {directory}")
    if args.repldump:
        GHOST["independent_playback"](build / "repldump", args.data_dir, replay, score, ENV, [])
    return {"elapsed_seconds": elapsed, "frames": score["finish_frame"],
            "penalty_frames": score["penalty_frames"], "total_frames": score["total_frames"]}


def outcome(baseline, candidate):
    if baseline is None:
        return "both_dnf" if candidate is None else "wins"
    if candidate is None or candidate > baseline:
        return "losses"
    return "wins" if candidate < baseline else "ties"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for path in ("baseline", "candidate", "data-dir", "output"):
        parser.add_argument("--" + path, type=lambda s: Path(s).resolve(), required=True)
    parser.add_argument("--corpus", type=Path, default=HERE / "rpls_golden/replays.zip")
    parser.add_argument("--mode", choices=(*MODES, "both"), default="both")
    strategies = ("route", "pace", "legacy", "state")
    parser.add_argument("--baseline-strategy", choices=strategies, default="legacy",
                        help="Baseline Genghost strategy (default: legacy)")
    parser.add_argument("--strategy", choices=strategies, default="route",
                        help="Candidate Genghost strategy (default: route)")
    parser.add_argument("--car", default="PMIN")
    parser.add_argument("--seconds", type=int, default=10)
    parser.add_argument("--evaluations", type=int,
                        help="Use a fixed Genghost candidate budget instead of elapsed seconds")
    parser.add_argument("--frames", type=int, default=MAX_FRAMES,
                        help="UNIT race length cap in frames at 20 Hz (default: %(default)s)")
    parser.add_argument("--count", type=int, default=6)
    parser.add_argument("--offset", type=int, default=0)
    parser.add_argument("--repldump", action="store_true", help="Also verify ghosts with repldump")
    args = parser.parse_args()
    if min(args.seconds, args.frames, args.count) <= 0 or args.offset < 0:
        parser.error("Use positive seconds, frames and count and a nonnegative offset")
    if args.evaluations is not None and (args.evaluations <= 0 or args.mode == "unit"):
        parser.error("--evaluations requires a positive count and --mode ghost or both")
    tracks = held_out_tracks(args.corpus)
    if args.offset + args.count > len(tracks):
        parser.error(f"Selection exceeds {len(tracks)} held-out layouts")
    if args.output.exists():
        parser.error("--output must be a new directory")
    args.output.mkdir(parents=True)
    modes = MODES if args.mode == "both" else (args.mode,)
    totals = {mode: dict(wins=0, ties=0, losses=0, both_dnf=0, baseline_dnf=0, candidate_dnf=0)
              for mode in modes}
    summary = {"options": vars(args), "totals": totals, "pairs": []}
    for index in range(args.offset, args.offset + args.count):
        digest, (label, track) = tracks[index]
        source = args.output / f"{digest[:8]}.TRK"
        source.write_bytes(track)
        for mode in modes:
            pair = {"index": index, "track": label, "geometry_sha256": digest, "mode": mode}
            for arm in (ARMS if index % 2 == 0 else reversed(ARMS)):
                directory = args.output / source.stem / mode / arm
                directory.mkdir(parents=True)
                race = unit if mode == "unit" else ghost
                pair[arm] = race(args, arm, source, directory)
                frames = pair[arm]["total_frames"]
                if frames is None:
                    totals[mode][arm + "_dnf"] += 1
                pair[arm]["total_seconds"] = frames / FPS if frames is not None else None
            result = outcome(*(pair[arm]["total_frames"] for arm in ARMS))
            totals[mode][result] += 1
            pair["outcome"] = result
            summary["pairs"].append(pair)
            output = json.dumps(summary, indent=2, default=str)
            (args.output / "summary.json").write_text(output + "\n")
            scores = [pair[arm]["total_seconds"] for arm in ARMS]
            print(index, label, mode, *("DNF" if s is None else f"{s:.2f}s" for s in scores),
                  result, flush=True)
    print(json.dumps(totals, indent=2))


if __name__ == "__main__":
    main()
