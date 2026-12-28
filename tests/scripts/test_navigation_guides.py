"""Command-line diagnostics for incomplete navigation guides."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

CHECKER = Path(__file__).resolve().parents[2] / "scripts/check-navigation-guides.py"


class NavigationGuidesTest(unittest.TestCase):
    def check_errors(self, root):
        result = subprocess.run(
            [sys.executable, CHECKER, root], capture_output=True, text=True
        )
        self.assertEqual(result.returncode, 1)
        self.assertNotIn("Traceback", result.stderr)
        return result.stderr.splitlines()

    def test_empty_directory(self):
        with tempfile.TemporaryDirectory() as root:
            errors = self.check_errors(root)
            self.assertIn("docs/ARCHITECTURE.md: missing", errors)
            self.assertIn("app/README.md: missing", errors)
            self.assertIn("game/README.md: missing", errors)

    def test_missing_document_still_checks_guide_sources(self):
        with tempfile.TemporaryDirectory() as root:
            guide = Path(root) / "app/README.md"
            guide.parent.mkdir()
            guide.write_text("`app/missing.cpp` `Client::move`")
            errors = self.check_errors(root)
            self.assertIn("app/README.md: app/missing.cpp does not exist", errors)
            self.assertNotIn(
                "docs/ARCHITECTURE.md: does not link app/README.md", errors
            )
