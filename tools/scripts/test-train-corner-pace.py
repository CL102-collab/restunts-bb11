#!/usr/bin/env python3
"""Check corner calibration and its split against the held-out benchmark."""

import hashlib
from pathlib import Path
import runpy
import struct
import unittest
import zipfile


HERE = Path(__file__).resolve().parent
PACE = runpy.run_path(str(HERE / "train-corner-pace.py"))
HUMAN = PACE["HUMAN"]
BENCHMARK = runpy.run_path(str(HERE / "benchmark-corner-pace.py"))


def turn_dump(yaws):
    """Make level, fully grounded turns at twice the reference speed."""
    dump = bytearray(2 + HUMAN.STATE_SIZE * len(yaws))
    struct.pack_into("<H", dump, 0, len(yaws))
    for index, yaw in enumerate(yaws):
        player = 2 + HUMAN.STATE_SIZE * index + HUMAN.PLAYER
        struct.pack_into("<h", dump, player + 24, yaw)
        struct.pack_into("<h", dump, player + 32, -40)
        struct.pack_into("<H", dump, player + 44, 160 * 256)
        struct.pack_into("<h", dump, player + 54, 8)
        struct.pack_into("<h", dump, player + 70, 400)
        struct.pack_into("<5B", dump, player + 193, 4, 1, 1, 1, 1)
    return dump


class CornerPaceTests(unittest.TestCase):
    def test_hash_ignores_only_horizon_and_padding(self):
        track = bytearray(1802)
        digest = hashlib.sha256(bytes(1800)).hexdigest()
        track[900] = track[-1] = 1
        self.assertEqual(PACE["geometry"](track), digest)
        for index in (0, 899, 901, 1800):
            track[index] = 1
            self.assertNotEqual(PACE["geometry"](track), digest)
            track[index] = 0

    def test_actual_benchmark_and_training_are_disjoint(self):
        corpus = HERE / "rpls_golden/replays.zip"
        with zipfile.ZipFile(corpus) as archive:
            groups, held_out = PACE["training_groups"](archive)
        tested = {key for key, _ in BENCHMARK["held_out_tracks"](corpus)}
        self.assertTrue(groups and tested)
        self.assertEqual(tested, held_out)
        self.assertTrue(tested.isdisjoint(groups))

    def test_unit_scores_include_penalties_and_reject_unverified_steps(self):
        log = ("fixed_work=0 preparation_ready=1\n"
               "opponent=7 frame_rate=20 frames=400 penalty_frames=15 finished=1 max_stall_frames=30\n"
               "replay_verified_frames=400\n")
        score = BENCHMARK["unit_score"](log, 10.1, "race")
        self.assertEqual(score["total_frames"], 415)
        self.assertEqual(score["longest_stop_seconds"], 1.5)
        self.assertTrue(score["prepared_lap"])
        with self.assertRaises(ValueError):
            BENCHMARK["unit_score"](log.replace("verified_frames=400", "verified_frames=399"),
                                    10.1, "race")
        dnf = BENCHMARK["unit_score"](log.replace("finished=1", "finished=0"), 10.1, "race")
        self.assertIsNone(dnf["total_frames"])
        self.assertEqual(BENCHMARK["outcome"](None, None), "both_dnf")
        self.assertEqual(BENCHMARK["outcome"](None, 415), "wins")
        self.assertEqual(BENCHMARK["outcome"](415, None), "losses")

    def test_one_sample_per_bend_and_signed_heading_wrap(self):
        dump = turn_dump([992, 1008, 0, 16, 32])
        self.assertEqual(list(PACE["turns"](dump, 5)), [(2.0, False)])
        dump[2 + HUMAN.PLAYER + 199] = 1
        self.assertEqual(list(PACE["turns"](dump, 5)), [(2.0, True)])

    def test_short_corrections_and_straights_are_excluded(self):
        self.assertFalse(list(PACE["turns"](turn_dump([0, 24, 48, 72]), 4)))
        self.assertFalse(list(PACE["turns"](turn_dump([0, 2, 4, 6, 8]), 5)))

    def test_loss_of_surface_tilt_and_reversals_break_the_run(self):
        for offset, value in ((194, 0), (196, 4), (26, 16), (28, 16), (32, 40), (70, 0)):
            with self.subTest(offset=offset):
                dump = turn_dump([0, 16, 32, 48, 64])
                middle = 2 + HUMAN.STATE_SIZE * 2 + HUMAN.PLAYER
                struct.pack_into("<B" if offset >= 194 else "<h", dump, middle + offset, value)
                self.assertFalse(list(PACE["turns"](dump, 5)))


if __name__ == "__main__":
    unittest.main()
