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
    return bodies


def building_body(building_type: str) -> BuildingBody:
    return building_bodies().get(building_type) or BuildingBody(*FALLBACK_BODY)
