"""The ground dumps of map_surface_field.py."""

import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))

import map_surface_field  # noqa: E402


class SurfaceCacheTest(unittest.TestCase):
    def test_two_maps_of_one_name_keep_their_own_ground(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            probe = root / "probe"
            probe.write_text('#!/bin/sh\ncp "$1" "$2"\n', encoding="utf-8")
            probe.chmod(0o755)
            dumps = []
            for version in ("old", "new"):
                map_path = root / version / "map_pass.json"
                map_path.parent.mkdir()
                map_path.write_text(version, encoding="utf-8")
                dumps.append(
                    map_surface_field._probe_output(map_path, probe, root / "cache")
                )
            self.assertEqual([dump.read_text() for dump in dumps], ["old", "new"])


if __name__ == "__main__":
    unittest.main()
