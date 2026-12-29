"""Remove duplicate artwork and map-generation byproducts from a staged release."""

import argparse
import re
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# Only art the game can read from Qt resources. The editor still reads
# campaign_base_color and terrain_height from disk. Audio streams, maps,
# shaders and modifiable data must also stay loose, even if listed in a QRC.
ART = re.compile(
    r"assets/(?:ui/.+\.png|visuals/(?:miniatures|ui)/.+\.png|"
    r"visuals/load_screen_[123]\.png|campaign_map/battles/.+\.png|"
    r"campaign_map/campaign_(?:(?:water|fields|provinces|arrival)\.png|painted\.jpg))"
)
# Diagnostic outputs of tools/map_pipeline/pipeline.py, never runtime inputs.
INTERMEDIATES = {
    "campaign_preview.png",
    "coastlines.obj",
    "land_mesh.obj",
    "land_uv.geojson",
    "manifest.json",
    "rivers.obj",
}


def embedded_art(qrc: Path, manifest: Path) -> set[str]:
    paths = set(manifest.read_text(encoding="utf-8").splitlines())
    for item in ET.parse(qrc).findall("./qresource[@prefix='/']/file"):
        path = (item.text or "").strip()
        if item.get("alias", path) == path:
            paths.add(path)
    return {path for path in paths if ART.fullmatch(path)}


def compact(root: Path, manifest: Path, assets: Path) -> None:
    source = (root / "assets").resolve(strict=True)
    stage = assets.resolve(strict=True)
    if stage.is_relative_to(source) or stage.name != "assets":
        raise ValueError(f"Expected a staged assets directory, got {assets}")

    embedded = embedded_art(root / "assets.qrc", manifest)
    skipped = 0
    saved = 0
    # Walk the package, never unlink paths supplied by a resource manifest.
    for file in stage.rglob("*"):
        if not file.is_file():
            continue
        rel = file.relative_to(stage)
        if f"assets/{rel.as_posix()}" not in embedded and not (
            rel.parent == Path("campaign_map") and rel.name in INTERMEDIATES
        ):
            continue
        if file.is_symlink() or not file.resolve().is_relative_to(stage):
            raise ValueError(f"Unexpected link in staged assets: {file}")
        if file.read_bytes() != (source / rel).read_bytes():
            raise ValueError(f"Staged file differs from source: {file}")
        saved += file.stat().st_size
        skipped += 1
        file.unlink()
    print(f"Omitted {skipped} redundant files ({saved:,} bytes before compression)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("assets", type=Path)
    args = parser.parse_args()
    compact(ROOT, args.manifest, args.assets)
