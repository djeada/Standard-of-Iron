"""Only files with a usable Qt copy may disappear from release staging."""

import importlib.util
import shutil
import tempfile
import unittest
from pathlib import Path

SPEC = importlib.util.spec_from_file_location(
    "compact_package",
    Path(__file__).resolve().parents[2] / "scripts/compact_package.py",
)
package = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(package)


class CompactPackageTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.assets = self.root / "assets"
        self.stage = self.root / "bin/assets"
        self.manifest = self.root / "embedded-assets.txt"
        self.manifest.write_text("assets/ui/wall/stone.png\n", encoding="utf-8")
        (self.root / "assets.qrc").write_text(
            '<RCC><qresource prefix="/">'
            "<file>assets/visuals/load_screen_1.png</file>"
            "<file>assets/campaign_map/terrain_height.png</file>"
            '<file alias="other.png">assets/ui/aliased.png</file>'
            "</qresource></RCC>",
            encoding="utf-8",
        )
        self.keep = {
            "ui/aliased.png",
            "ui/loose.png",
            "audio/audio_manifest.json",
            "creatures/horse.bpat",
            "meshes/bodies.rmpk",
            "maps/map_carthage.json",
            "campaign_map/terrain_height.png",
            "campaign_map/campaign_base_color.png",
            "campaign_map/campaign_painted.jpg",
        }
        self.drop = {
            "visuals/load_screen_1.png",
            "ui/wall/stone.png",
            "campaign_map/land_mesh.obj",
        }
        for name in self.keep | self.drop:
            file = self.assets / name
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_bytes(name.encode())
        shutil.copytree(self.assets, self.stage)

    def test_prepopulated_package_and_repeated_runs(self):
        for _ in range(2):
            package.compact(self.root, self.manifest, self.stage)
            for name in self.drop:
                self.assertFalse((self.stage / name).exists())
                self.assertTrue((self.assets / name).exists())
            for name in self.keep:
                self.assertEqual((self.stage / name).read_bytes(), name.encode())

    def test_campaign_art_depends_on_actual_build(self):
        self.manifest.write_text(
            "assets/campaign_map/campaign_painted.jpg\n"
            "assets/campaign_map/campaign_base_color.png\n",
            encoding="utf-8",
        )
        package.compact(self.root, self.manifest, self.stage)
        self.assertFalse((self.stage / "campaign_map/campaign_painted.jpg").exists())
        self.assertTrue((self.stage / "campaign_map/campaign_base_color.png").exists())
        self.assertTrue((self.stage / "ui/wall/stone.png").exists())

    def test_refuse_source_tree_or_mismatched_copies(self):
        with self.assertRaises(ValueError):
            package.compact(self.root, self.manifest, self.assets)
        (self.stage / "ui/wall/stone.png").write_bytes(b"custom")
        with self.assertRaises(ValueError):
            package.compact(self.root, self.manifest, self.stage)
        self.assertEqual((self.stage / "ui/wall/stone.png").read_bytes(), b"custom")
