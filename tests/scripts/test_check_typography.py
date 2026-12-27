"""Only active QML declarations should trigger font size diagnostics."""

import runpy
import tempfile
import unittest
from pathlib import Path

check = runpy.run_path(
    str(Path(__file__).resolve().parents[2] / "scripts/check-typography.py")
)["check"]


class TypographyTests(unittest.TestCase):
    def test_full_line_comments_leave_active_declarations_on_line_four(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "Label.qml"
            cases = (
                ("font.pixelSize: Design.Typography.body", None),
                ("font.pixelSize: 11 // old size", "hard-coded font size: 11"),
                ("font.pointSize: 9", "font.pointSize is DPI-dependent"),
            )
            for indent in ("", "    "):
                for declaration, warning in cases:
                    with self.subTest(indent=indent, declaration=declaration):
                        path.write_text(
                            "Text {\n"
                            f"{indent}// font.pixelSize: 11\n"
                            f"{indent}// font.pointSize: 9\n"
                            f"    {declaration}\n"
                            "}\n",
                            encoding="utf-8",
                        )
                        problems = check(path)
                        if warning is None:
                            self.assertEqual(problems, [])
                        else:
                            self.assertEqual(len(problems), 1)
                            self.assertIn(f"{path}:4: {warning}", problems[0])
