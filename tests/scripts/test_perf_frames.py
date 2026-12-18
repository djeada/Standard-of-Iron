"""Regression tests for the swap trace and generated local workloads."""

import csv
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts" / "perf"))
try:
    from frame_stats import (
        analyze,
        distribution,
        frames,
        simulation_rate,
        worst_cluster,
    )
    from run import inactive_desktop, validate_extent
    from workloads import eight_seats, fixture
finally:
    sys.path.pop(0)


class SwapIntervalsTest(unittest.TestCase):
    def test_preset_scaling_preserves_the_window_and_checks_the_render_target(self):
        report = dict(
            window_pixels=dict(width=1280, height=720),
            render_target_pixels=dict(width=960, height=540),
            use_preset_scale=True,
        )
        validate_extent(report, "1280x720", True)
        with self.assertRaises(ValueError):
            validate_extent(report, "960x540", True)
        with self.assertRaises(ValueError):
            validate_extent(report, "1280x720", False)
        report["render_target_pixels"]["width"] = 1920
        with self.assertRaises(ValueError):
            validate_extent(report, "1280x720", True)
        validate_extent(
            dict(render_target_pixels=dict(width=1280, height=720)), "1280x720", False
        )

    def test_desktop_switch_invalidates_timing(self):
        with tempfile.TemporaryDirectory() as directory:
            vt = Path(directory) / "active"
            self.assertFalse(inactive_desktop({"XDG_VTNR": "7"}, vt))
            vt.write_text("tty7\n")
            self.assertFalse(inactive_desktop({}, vt))
            self.assertFalse(inactive_desktop({"XDG_VTNR": "7"}, vt))
            self.assertTrue(inactive_desktop({"XDG_VTNR": "8"}, vt))

    def trace(self, swaps):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        path = Path(directory.name) / "frames.csv"
        with path.open("w", newline="") as out:
            writer = csv.writer(out)
            writer.writerow(
                "start_ns,swap_ns,render_ms,cpu_ms,rpg,dropped_ticks,"
                "gpu_shadow_ms,gpu_color_ms,gpu_post_ms".split(",")
            )
            for index, (start, swap) in enumerate(swaps):
                gpu = [1, 2, 0.5] if index % 2 else ["", "", ""]
                writer.writerow(
                    [start * 10**6, swap * 10**6, 3, 2, int(index == 2), index, *gpu]
                )
        return path

    def test_adjacent_swaps_include_the_tail_and_exclude_warmup(self):
        path = self.trace([(1, 30), (32, 90), (91, 100), (101, 140), (141, 0)])
        data = analyze(path, 0.080)
        self.assertEqual(data["frames"], 2)
        self.assertEqual(data["interval_ms"]["p50"], 10)
        self.assertEqual(data["interval_ms"]["p95"], 40)
        self.assertEqual(data["fps"], 40)
        self.assertEqual(data["warmup"]["max"], 60)
        self.assertEqual(data["hitches"], 1)
        self.assertEqual(data["rpg"]["fps"], 100)
        self.assertEqual(data["rpg"]["gpu_ms"]["count"], 0)
        self.assertEqual(data["gpu_ms"]["count"], 1)
        self.assertEqual(data["gpu_ms"]["max"], 3.5)
        self.assertEqual(data["worst"][0]["tail_ms"], 36)
        self.assertEqual(data["worst"][0]["pre_ms"], 1)
        self.assertEqual(data["dropped_ticks"], 1)

    def test_table_and_perf_window_include_the_slow_interval(self):
        path = self.trace([(0, 20), (22, 50), (1030, 1040), (1041, 0)])
        data = analyze(path, 1, path.with_suffix(".table"))
        with path.with_suffix(".table").open() as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual([row["second"] for row in rows], ["0", "1"])
        self.assertEqual(rows[1]["gpu_ms"], "")
        self.assertEqual(int(rows[1]["worst_frame"]), 2)
        self.assertEqual(data["start_ns"], 50000000)
        self.assertEqual(data["over_100"], 1)
        self.assertEqual(data["hitch_time_ms"], 990)
        self.assertEqual(data["worst"][0]["previous_swap_ns"], 50000000)
        self.assertIsNone(data["ticks_per_second"])

    def test_hitch_clusters_end_on_missing_swaps_and_short_frames(self):
        path = self.trace(
            [
                (0, 10),
                (11, 50),
                (51, 90),
                (91, 100),
                (101, 140),
                (141, 0),
                (200, 220),
                (221, 280),
            ]
        )
        result = analyze(path, 0)
        self.assertEqual(result["longest_hitch_cluster"], 2)
        self.assertEqual(result["hitches"], 4)
        self.assertEqual(result["hitch_time_ms"], 180)
        self.assertAlmostEqual(result["hitches_per_minute"], 60000 * 4 / 190)
        self.assertEqual(worst_cluster(list(frames(path))[-2:]), 1)

    def test_tick_rate_uses_elapsed_time_between_observations(self):
        first = dict(start_ns=10000000, render_ms=2, simulation_tick=17)
        last = dict(start_ns=1009000000, render_ms=3, simulation_tick=77)
        self.assertEqual(simulation_rate([first, last]), 60)
        self.assertIsNone(simulation_rate([last]))
        self.assertIsNone(simulation_rate([first, dict(last, simulation_tick=1)]))

    def test_missing_swap_does_not_inflate_intervals(self):
        path = self.trace([(1, 10), (11, 20), (21, 0), (101, 110), (111, 120)])
        self.assertEqual([r["interval_ms"] for r in frames(path)], [10, 10])
        self.assertEqual(analyze(path, 0)["missing_intervals"], 2)

    def test_empty_warm_or_missing_frames(self):
        self.assertEqual(distribution([None]), {"count": 0})
        with self.assertRaises(ValueError):
            analyze(self.trace([]), 0)
        with self.assertRaises(ValueError):
            analyze(self.trace([(1, 10), (11, 20)]), 1)


class WorkloadsTest(unittest.TestCase):
    def test_four_a_side(self):
        level = eight_seats()
        for owner in range(1, 9):
            troops = [s for s in level["spawns"] if s["player_id"] == owner]
            self.assertEqual(len(troops), 24)
            self.assertTrue(all(s["team_id"] == 2 - owner % 2 for s in troops))
            self.assertEqual(
                sum(s["player_id"] == owner for s in level["structures"]), 9
            )

    def test_spectator_uses_simulation_coverage(self):
        with tempfile.TemporaryDirectory() as root:
            for name in ("observer", "players"):
                args = fixture(name, Path(root) / name)
                data = json.loads(Path(args[-1]).read_text())
                self.assertEqual(
                    args[0], "--observe" if name == "observer" else "--play-skirmish"
                )
                self.assertIn(
                    "projectile_volley" if name == "observer" else "melee_contact",
                    data["required_coverage"],
                )
                self.assertEqual(
                    any(a["action"] == "select_all" for a in data["actions"]),
                    name == "players",
                )

    def test_rpg_and_rts_start_with_the_same_battle(self):
        with tempfile.TemporaryDirectory() as root:
            levels = []
            for name in ("army", "rpg_army"):
                folder = Path(root) / name
                args = fixture(name, folder)
                data = json.loads(Path(args[-1]).read_text())
                actions = data["actions"]
                self.assertEqual(actions, sorted(actions, key=lambda a: a["at"]))
                self.assertIn("melee_contact", data["required_coverage"])
                self.assertEqual(
                    any(a["action"] == "commander_enter" for a in actions),
                    name == "rpg_army",
                )
                levels.append((folder / "battle.map.json").read_bytes())
            self.assertEqual(levels[0], levels[1])
