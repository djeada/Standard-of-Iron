#!/usr/bin/env python3
"""The ground each building draws, read from the engine's own tables.

``game/units/building_body.h`` holds every body in mesh units beside the scale a
spawn applies to it, and ``BuildingCollisionRegistry`` falls back to the
navigation size for a type that has no body.  Reading both from the sources
means a resized building is audited at its new size without anyone having to
remember a second table.
"""

from __future__ import annotations

import re
from dataclasses import dataclass
from functools import lru_cache
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
BODY_HEADER = REPO_ROOT / "game/units/building_body.h"
WALL_HEADER = REPO_ROOT / "game/core/wall_walk_geometry.h"
REGISTRY_SOURCE = REPO_ROOT / "game/systems/building_collision_registry.cpp"

FALLBACK_BODY = (2.0, 2.0, 0.0, 0.0)


@dataclass(frozen=True)
class BuildingBody:
    """World metres: full width and depth, and the offset from the position."""

    width: float
    depth: float
    offset_x: float = 0.0
    offset_z: float = 0.0


def _block(source: str, name: str) -> str:
    start = source.index(name)
    return source[start : source.index("}};", start)]


def _rows(block: str, values: int) -> dict[str, tuple[float, ...]]:
    number = r"\s*,\s*(-?\d+(?:\.\d+)?)F"
    return {
        match.group(1): tuple(float(value) for value in match.groups()[1:])
        for match in re.finditer(r'\{"(\w+)"' + number * values + r"\}", block)
    }


def _wall_bodies() -> dict[str, BuildingBody]:
    """WallWalk gives world metres directly, before any mesh conversion."""
    source = WALL_HEADER.read_text(encoding="utf-8")
    start = source.index("k_gatehouse{")
    gate = source[start : source.index("};", start)]

    def measure(text: str, name: str, suffix: str) -> float:
        match = re.search(rf"\b{name}\s*=\s*([\d.]+)F\s*{suffix}", text)
        if not match:
            raise ValueError(f"Cannot read {name} from {WALL_HEADER}")
        return float(match.group(1))

    length = measure(source, "k_piece_half_length", ";")
    thickness = measure(source, "k_half_thickness", ";")
    passage = measure(gate, "passage_half", r"\*\s*k_piece_half_length\s*,") * length
    tower = measure(gate, "tower_half", ",")
    return {
        "wall_segment": BuildingBody(2 * length, 2 * thickness),
        "wall_gate": BuildingBody(2 * (passage + 2 * tower), 2 * tower),
    }


@lru_cache(maxsize=1)
def building_bodies() -> dict[str, BuildingBody]:
    header = BODY_HEADER.read_text(encoding="utf-8")
    extents = _rows(_block(header, "k_building_body_extents{{"), 4)
    scales = _rows(_block(header, "k_building_spawn_scales{{"), 2)

    registry = REGISTRY_SOURCE.read_text(encoding="utf-8")
    start = registry.index("s_building_sizes")
    sizes = registry[start : registry.index("};\n", start)]
    bodies = {
        match.group(1): BuildingBody(float(match.group(2)), float(match.group(3)))
        for match in re.finditer(
            r'\{"(\w+)",\s*\{(\d+(?:\.\d+)?)F,\s*(\d+(?:\.\d+)?)F\}\}', sizes
        )
    }
    for name, values in extents.items():
        scale = scales.get(name, (1.0, 1.0))[0]
        bodies[name] = BuildingBody(*(value * scale for value in values))
    for style, dimensions in _rows(
        _block(header, "k_marketplace_landmark_plans{{"), 2
    ).items():
        bodies[f"marketplace_{style}"] = BuildingBody(*dimensions)
    bodies.update(_wall_bodies())
    return bodies


def building_body(building_type: str, style: str = "") -> BuildingBody:
    bodies = building_bodies()
    if style and (styled := bodies.get(f"{building_type}_{style}")):
        return styled
    return bodies.get(building_type) or BuildingBody(*FALLBACK_BODY)
