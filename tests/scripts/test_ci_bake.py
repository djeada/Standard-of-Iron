"""A restored bake is reusable only when the complete job still matches."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

WRAPPER = Path(__file__).resolve().parents[2] / "scripts/ci-bake.py"


class CachedBakeTest(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.recipe = self.root / "source recipe"
        self.recipe.write_text("first")
        self.output = self.root / "mesh"
        self.record = self.root / "bake.sha256"
        self.baker = self.root / "baker.py"
        self.baker.write_text(
            "from pathlib import Path\n"
            "print('baking')\n"
            "Path('mesh').write_text(Path('source recipe').read_text())\n"
            "Path('sidecar').write_text('metadata')\n"
        )

    def bake(self, profile="development", *, check=True):
        return subprocess.run(
            [
                sys.executable,
                WRAPPER,
                "--record",
                self.record,
                "--qt-version",
                "6.8.2",
                "--inputs",
                self.recipe,
                self.baker,
                "--outputs",
                self.output,
                "sidecar",
                "--",
                sys.executable,
                self.baker,
                profile,
            ],
            cwd=self.root,
            check=check,
            text=True,
            capture_output=True,
        )

    def test_reuse_checks_data_command_and_all_outputs(self):
        self.assertIn("baking", self.bake().stdout)
        self.recipe.touch()
        self.assertNotIn("baking", self.bake().stdout)
        self.recipe.write_text("second")
        self.assertIn("baking", self.bake().stdout)
        self.assertEqual(self.output.read_text(), "second")
        self.output.write_text("damaged")
        self.assertIn("baking", self.bake().stdout)
        (self.root / "sidecar").unlink()
        self.assertIn("baking", self.bake().stdout)
        self.assertIn("baking", self.bake("release").stdout)
        self.assertNotIn("baking", self.bake("release").stdout)

    def test_failed_bake_leaves_no_record(self):
        self.bake()
        self.baker.write_text("raise SystemExit(7)\n")
        self.assertEqual(self.bake(check=False).returncode, 7)
        self.assertFalse(self.record.exists())
