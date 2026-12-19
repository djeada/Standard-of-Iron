"""Small, deterministic fixtures for the cross-rate verifier."""

import json
import runpy
import tempfile
import unittest
from pathlib import Path

VERIFIER = runpy.run_path(
    str(Path(__file__).resolve().parents[2] / "scripts" / "compare_rpg_rates.py")
)
SCENARIO = "rpg_locomotion_hitch"


def fixture(directory, fps):
    directory.mkdir(parents=True)
    total = 36
    report = {
        "completed": True,
        "cancelled": False,
        "scenario": SCENARIO,
        "simulation_hz": 60,
        "presentation_fps": fps,
        "simulation_ticks": total,
        "elapsed_seconds": total / 60,
        "script_schedule": [{"step": 0, "after_tick": 12}],
        "world_digest": "1234",
        "environment": {"terrain_builds": 1, "terrain_render_configurations": 1},
    }
    ticks = [
        {
            "simulation_tick": tick,
            "input": {"move_axes": [int(tick > 12), 0]},
            "motor": {"accepted_displacement": 0.1 if tick > 12 else 0},
            "combat": {"damaging_contacts": int(tick > 25)},
        }
        for tick in range(1, total + 1)
    ]
    frames = []
    elapsed = 0.0
    hitches = iter([33, 50, 100, 100])
    while elapsed < total / 60 - 1e-10:
        hitch = next(hitches, 0)
        dt = hitch / 1000 if hitch else 1 / fps
        elapsed += dt
        tick = min(total, int(elapsed * 60 + 1e-8))
        frames.append(
            {
                "simulation_tick": tick,
                "hitch_ms": hitch,
                "presentation_seconds": elapsed,
                "presentation_delta_ms": 1000 * dt,
                "input_age_ms": (elapsed - (tick - 1) / 60) * 1000,
                "commander": {
                    "camera": {"valid": True, "eye_resolved": [0, 0, elapsed]},
                    "motor": {"presentation_alpha": 1.5},
                },
            }
        )
    report.update(rendered_frames=len(frames), presentation_seconds=elapsed)
    (directory / "report.json").write_text(json.dumps(report), encoding="utf-8")
    for name, rows in [("commander_ticks", ticks), ("trace", frames)]:
        (directory / f"{name}.jsonl").write_text(
            "".join(json.dumps(row) + "\n" for row in rows), encoding="utf-8"
        )


class CompareRpgRatesTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        for fps in VERIFIER["RATES"]:
            fixture(self.root / str(fps) / SCENARIO, fps)
        self.candidate = self.root / "144" / SCENARIO

    def test_equal_ticks_allow_different_frames_and_hitches(self):
        samples = VERIFIER["compare"](self.root, SCENARIO)
        self.assertEqual(len(samples), 7)
        self.assertEqual(len({run["frames"] for run in samples}), 7)
        for run in samples:
            self.assertEqual(run["hitches_ms"], [33, 50, 100, 100])
            self.assertGreaterEqual(run["peak_first_seen_input_ms"], 100)
            self.assertGreater(run["peak_eye_step_m"], 0)

    def test_tick_drift_fails_even_with_identical_final_digest(self):
        path = self.candidate / "commander_ticks.jsonl"
        original = path.read_text(encoding="utf-8")
        for field in ("input", "motor", "combat"):
            with self.subTest(field=field):
                rows = list(map(json.loads, original.splitlines()))
                rows[18][field]["unexpected"] = True
                path.write_text(
                    "".join(json.dumps(row) + "\n" for row in rows), encoding="utf-8"
                )
                with self.assertRaisesRegex(ValueError, f"{field} differs at tick 19"):
                    VERIFIER["compare"](self.root, SCENARIO)

    def test_changed_schedule_or_world_digest_fails(self):
        path = self.candidate / "report.json"
        original = path.read_text(encoding="utf-8")
        for field, value in (
            ("world_digest", "FFFF"),
            ("script_schedule", [{"step": 0, "after_tick": 11}]),
        ):
            with self.subTest(field=field):
                data = json.loads(original)
                data[field] = value
                path.write_text(json.dumps(data), encoding="utf-8")
                with self.assertRaisesRegex(ValueError, f"{field} differs"):
                    VERIFIER["compare"](self.root, SCENARIO)

    def test_duplicate_terrain_preparation_or_upload_fails(self):
        path = self.candidate / "report.json"
        original = path.read_text(encoding="utf-8")
        for field in ("terrain_builds", "terrain_render_configurations"):
            with self.subTest(field=field):
                data = json.loads(original)
                data["environment"][field] = 2
                path.write_text(json.dumps(data), encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "unexpected terrain rebuild"):
                    VERIFIER["compare"](self.root, SCENARIO)

    def test_truncated_render_or_tick_stream_is_incomplete(self):
        for name in ("commander_ticks", "trace"):
            with self.subTest(name=name):
                path = self.candidate / f"{name}.jsonl"
                original = path.read_text(encoding="utf-8")
                path.write_text("\n".join(original.splitlines()[:-1]), encoding="utf-8")
                with self.assertRaises(ValueError):
                    VERIFIER["compare"](self.root, SCENARIO)
                path.write_text(original, encoding="utf-8")


if __name__ == "__main__":
    unittest.main()
