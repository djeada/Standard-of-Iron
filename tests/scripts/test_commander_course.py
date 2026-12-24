"""Checks for the production mission variants and the captured evidence gate."""

import importlib.util
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "commander_course", ROOT / "scripts/commander_course.py"
)
course = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(course)
ROUTES = course.read(course.FEEL / "course.routes.json")["routes"]


def bridge_samples():
    samples = []
    for frame in range(ROUTES["bridge"]["seconds"] * course.FPS):
        z = min(90, 50 + frame / 15)
        samples.append(
            {
                "frame": frame,
                "tick": frame,
                "active": 12 <= frame < 750,
                "seed": course.SEED,
                "on_bridge": 53 <= z < 75,
                "ford_depth": 0.0,
                "height_over_ground": 0.0,
                "commander": {
                    "sequence": frame,
                    "input": {"jump_consumed_sequence": 0},
                    "motor": {
                        "position": [20.5, 2 if z >= 89 else 0, z - 63.5],
                        "grounded": True,
                        "displacement_source": "walk",
                    },
                    "combat": {
                        "damaging_contacts": 0,
                        "action_running": False,
                        "guard_active": False,
                    },
                },
            }
        )
    return samples


class CommanderCourseTest(unittest.TestCase):
    def test_only_the_player_start_and_camera_move_between_takes(self):
        base = course.read(course.FEEL / "course.map.json")
        with tempfile.TemporaryDirectory() as tmp:
            for name, route in ROUTES.items():
                with self.subTest(route=name):
                    stage = Path(tmp) / name
                    course.prepare(stage, route)
                    mission = course.read(stage / "course.mission.json")
                    level = course.read(stage / mission["map_path"])
                    x, z = route["start"]
                    self.assertEqual(level["camera"]["center"], [x, 0, z])
                    self.assertEqual(
                        level["spawns"][0], dict(base["spawns"][0], x=x, z=z)
                    )
                    level["spawns"][0] = base["spawns"][0]
                    level["camera"] = base["camera"]
                    self.assertEqual(level, base)
                    self.assertLess(
                        course.read(stage / "input.action.json")["actions"][-1]["at"],
                        route["seconds"],
                    )

    def test_reaching_the_crest_requires_a_dry_bridge_crossing(self):
        samples = bridge_samples()
        report = course.inspect_trace("bridge", ROUTES["bridge"], samples)
        self.assertTrue(report["checkpoint_reached"])
        samples[200]["ford_depth"] = 0.45
        report = course.inspect_trace("bridge", ROUTES["bridge"], samples)
        self.assertFalse(report["checkpoint_reached"])

    def test_missing_and_stale_ticks_do_not_count_as_evidence(self):
        for key in ("sequence", "tick", "seed", "frame"):
            with self.subTest(key=key):
                samples = bridge_samples()
                if key == "sequence":
                    samples[100]["commander"]["sequence"] -= 1
                else:
                    samples[100][key] = 1000
                with self.assertRaises(ValueError):
                    course.inspect_trace("bridge", ROUTES["bridge"], samples)


if __name__ == "__main__":
    unittest.main()
