"""Contract checks for five-second captures. No game window needed."""

import copy
import importlib
import json
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
hooks = importlib.import_module("gameplay_hooks")
promo = importlib.import_module("promo-edit")


class GameplayHooksTest(unittest.TestCase):
    def setUp(self):
        self.book = hooks.read(hooks.RECIPES)

    def test_authored_cameras_hud_and_duration(self):
        hooks.validate(self.book)
        original = copy.deepcopy(self.book)
        self.assertEqual(
            {h["name"] for h in self.book["hooks"]},
            {"elephants", "bridge", "commander", "settlement", "sepulcher"},
        )
        for hook in self.book["hooks"]:
            for overlay in self.book["overlays"]:
                spec = hooks.make_spec(self.book, hook, overlay)
                shot = spec["shots"][0]
                self.assertEqual(spec["gameplay_ui"], overlay == "gameplay")
                self.assertEqual(shot["duration"] * spec["fps"], 300)
                self.assertEqual(promo.camera_offences(spec), [])
                if "scenario" in hook:
                    portrait = shot["vertical"]
                    self.assertEqual(
                        (portrait["width"], portrait["height"]), (1080, 1920)
                    )
                    self.assertNotIn("scenario", portrait)
                    self.assertEqual(
                        promo.camera_offences({"shots": [{**shot, **portrait}]}), []
                    )
        self.assertEqual(self.book, original)

    def test_drift_is_an_error(self):
        for name, field, bad in [
            ("commander", "seed", 42),
            ("settlement", "start", 6),
            ("bridge", "camera", []),
            ("elephants", "name", "bridge"),
        ]:
            with self.subTest(name=name, field=field):
                book = copy.deepcopy(self.book)
                next(h for h in book["hooks"] if h["name"] == name)[field] = bad
                with self.assertRaises(ValueError):
                    hooks.validate(book)

    def test_verification_needs_real_commands_and_digest_checks(self):
        good = "SOI_REPLAY_VERIFY: PASS - 2 commands, 10 digests matched"
        hooks.verify_replay(good)
        for log in [
            "",
            good.replace("2 commands", "0 commands"),
            good.replace("10 digests", "0 digests"),
            good + "\nSOI_REPLAY_VERIFY: FAIL",
        ]:
            with self.assertRaises(ValueError):
                hooks.verify_replay(log)

    @patch("gameplay_hooks.subprocess.check_output")
    def test_export_rejects_truncation_wrong_aspect_and_unplanned_audio(self, probe):
        stream = dict(
            codec_type="video",
            width=1080,
            height=1920,
            nb_frames="300",
            duration="5.000",
            avg_frame_rate="60/1",
        )
        dims = self.book["outputs"]["vertical"]
        probe.return_value = json.dumps({"streams": [stream]})
        hooks.verify_output("take.mp4", dims, self.book)
        for streams in [
            [{**stream, "nb_frames": "299"}],
            [{**stream, "width": 1920, "height": 1080}],
            [{**stream, "avg_frame_rate": "30/1"}],
            [stream, {"codec_type": "audio"}],
        ]:
            probe.return_value = json.dumps({"streams": streams})
            with self.assertRaises(ValueError):
                hooks.verify_output("take.mp4", dims, self.book)
