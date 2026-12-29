"""Offline tests with synthetic log lines and pixel rows. No game assets needed."""

import unittest
from pathlib import Path
from unittest.mock import patch
from tempfile import TemporaryDirectory
import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "platform/macos"))
import combat


def phase(name):
    return f"[2026-01-01 00:00:00] Battle: state change to {name}, (from bs_none). 11\n"


LOG = (
    phase("bs_create")
    + phase("bs_start_round")
    + "RERANK-POS guid=1 (a) rank=0x1 pos=1\n"
    "RERANK-POS guid=8 (b) rank=0x3 pos=1\n"
    "RERANK-POS guid=9 (c) rank=0x4 pos=3\n" + phase("bs_turn_select_skill")
)


class Combat(unittest.TestCase):
    def setUp(self):
        self.im = np.zeros((810, 1440, 3), dtype=np.uint8)
        self.im[518, 530:630] = [110, 160, 180]
        self.im[525, 543:618] = [10, 40, 120]
        self.im[525, 830:980] = [10, 40, 120]
        self.im[525, 1032:1107] = [10, 40, 120]
        self.im[513, 830:980] = [20, 60, 140]

    def test_battle_boundary_and_pid(self):
        phase_info, pos = combat.log_state(LOG + "] Battle!\n" + LOG, 11)
        self.assertEqual(phase_info["round"], 1)
        self.assertEqual(pos[(8, "b")], [1, 2])
        self.assertIsNone(combat.log_state(LOG, 99)[0])

    def test_unknown_on_overlay_end_and_wrong_size(self):
        for image, log in [
            (np.zeros_like(self.im), LOG),
            (self.im, LOG + phase("bs_after_turn")),
            (self.im[:600], LOG),
        ]:
            result = combat.analyze(image, 11, log, None)
            self.assertEqual(result["status"], "unknown")
            self.assertIsNone(result["actor"])

    def test_live_actor_and_wide_target_without_saves(self):
        with TemporaryDirectory() as folder:
            data = Path(folder)
            (data / "heroes/a").mkdir(parents=True)
            with (
                patch.object(
                    combat, "numeric", side_effect=[[12, 12], [20, 20], [4, 200]]
                ),
                patch.object(
                    combat, "skills", return_value=[dict(id="test", lit=True)] * 2
                ),
            ):
                result = combat.analyze(self.im, 11, LOG, None, data, (1069, 340))
        self.assertEqual(result["actor"]["heroClass"], "a")
        self.assertEqual(result["units"][-1]["rank"], 3)
        self.assertEqual(result["units"][-1]["hp"], [12, 12])
        self.assertNotIn("hp", result["units"][1])
        self.assertEqual(result["highlightedEnemies"], [1])
        self.assertIsNone(result["snapshot"])

    def test_unmatched_marker(self):
        self.im[518, 300:395] = [110, 160, 180]
        self.assertIsNone(combat.analyze(self.im, 11, LOG, None)["actor"])

    def test_stale_formation_is_not_merged(self):
        info, pos = combat.log_state(LOG + "RERANK-POS guid=1 (a) rank=0x2 pos=2\n", 11)
        self.assertEqual(pos, {(1, "a"): [2]})


if __name__ == "__main__":
    unittest.main()
