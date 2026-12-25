#!/usr/bin/env python3
"""The points a map's water feature is made of, in authored coordinates.

A river is either a polyline (``start``/``end``/``waypoints``) or a ring
(``"shape": "ring"`` with ``x``, ``z``, ``radius`` and optionally ``radius_z``
and ``segments``): a moat, an oxbow, a lake outlet that closes on itself. The
engine expands a ring in ``game/map/river_geometry.h``; this is that expansion
for the tools, and the two must agree point for point or a road generated
against the tools' moat lands in the engine's water.
"""

from __future__ import annotations

import math
import re
from collections.abc import Callable
from functools import lru_cache
from itertools import pairwise
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
RIBBON_HEADER = REPO_ROOT / "game/map/river_ribbon.h"

RING_DEFAULT_SEGMENTS = 48
RING_MIN_SEGMENTS = 12
RING_MAX_SEGMENTS = 256


def is_ring_river(feature: dict) -> bool:
    return str(feature.get("shape", "")).lower() == "ring"


def ring_river_points(feature: dict) -> list[list[float]]:
    """Closed loop, first point repeated last, as the engine lays it."""
    cx = float(feature.get("x", 0.0))
    cz = float(feature.get("z", 0.0))
    radius_x = float(feature.get("radius", 0.0))
    radius_z = float(feature.get("radius_z", radius_x))
    segments = int(feature.get("segments", RING_DEFAULT_SEGMENTS))
    segments = max(RING_MIN_SEGMENTS, min(RING_MAX_SEGMENTS, segments))
    points: list[list[float]] = []
    for index in range(segments + 1):
        angle = 2.0 * math.pi * (index % segments) / segments
        points.append(
            [cx + math.cos(angle) * radius_x, cz + math.sin(angle) * radius_z]
        )
    return points


def river_points(feature: dict) -> list[list[float]]:
    """Every point of a water feature, whichever way it was authored."""
    if is_ring_river(feature):
        return ring_river_points(feature)
    raw = feature.get("waypoints") or [feature.get("start"), feature.get("end")]
    return [[float(point[0]), float(point[1])] for point in raw if point]


RIVER_RIBBON_WIDTH_SCALE = 1.08
"""`k_river_ribbon_shape.width_scale` in game/map/river_ribbon.h."""

RIVER_QUAY_WIDTH_SCALE = 1.15
"""`k_cut_channel_quay_scale` in game/map/bridge_geometry.h."""

DEFAULT_LAKE_SIZE = 8.0


def river_water_half_width(feature: dict, default_width: float) -> float:
    """Half the width of the water a river draws, quay line to centre.

    A river given its own water level is a cut channel whose quay stands at 1.15
    of the authored width; one that follows the ground draws its ribbon at 1.08.
    """
    scale = RIVER_QUAY_WIDTH_SCALE if "height" in feature else RIVER_RIBBON_WIDTH_SCALE
    return float(feature.get("width", default_width)) * 0.5 * scale


class Lake:
    """`Game::Map::Lake` and `point_in_lake` from game/map/terrain_features.h."""

    def __init__(
        self,
        x: float,
        z: float,
        width: float,
        depth: float,
        rotation: float = 0.0,
        shape: str = "natural",
        phase_x: float | None = None,
        phase_z: float | None = None,
        ornamental: bool = False,
    ):
        self.x = x
        self.z = z
        self.width = width
        self.depth = depth
        self.rotation = rotation
        self.shape = shape or "natural"
        self.ornamental = ornamental
        self.phase = (x if phase_x is None else phase_x) * 0.071 + (
            z if phase_z is None else phase_z
        ) * 0.113

    def boundary_scale(self, angle: float) -> float:
        if self.shape == "round":
            return 1.0
        if self.shape == "basin":
            cosine, sine = abs(math.cos(angle)), abs(math.sin(angle))
            return (cosine**12 + sine**12) ** (-1.0 / 12.0)
        wobble = (
            1.0
            + math.sin(angle * 3.0 + self.phase) * 0.055
            + math.sin(angle * 7.0 - self.phase * 1.7) * 0.025
        )
        return min(1.10, max(0.90, wobble))

    def contains(self, x: float, z: float, padding: float = 0.0) -> bool:
        angle = -math.radians(self.rotation)
        cosine, sine = math.cos(angle), math.sin(angle)
        dx, dz = x - self.x, z - self.z
        normal_x = (dx * cosine - dz * sine) / max(self.width * 0.5 + padding, 1e-4)
        normal_z = (dx * sine + dz * cosine) / max(self.depth * 0.5 + padding, 1e-4)
        return math.hypot(normal_x, normal_z) <= self.boundary_scale(
            math.atan2(normal_z, normal_x)
        )

    @property
    def reach(self) -> float:
        """A radius outside which no point can be wet."""
        return math.hypot(self.width, self.depth) * 0.5 * 1.15


def map_lakes(map_data: dict) -> list[Lake]:
    """Every lake a map holds, authored as a lake or as lake terrain."""
    grid = map_data.get("grid") or {}
    world_space = str(map_data.get("coord_system", "grid")).lower() == "world"
    tile = float(grid.get("tile_size", 1.0) or 1.0)
    half_width = float(grid.get("width", 0) or 0) * 0.5 - 0.5
    half_height = float(grid.get("height", 0) or 0) * 0.5 - 0.5

    entries = [
        entry
        for entry in map_data.get("terrain") or []
        if str(entry.get("type", "")).lower() == "lake"
    ]
    entries += map_data.get("lakes") or []

    lakes = []
    for entry in entries:
        center = entry.get("center") or [entry.get("x"), entry.get("z")]
        if not center or center[0] is None:
            continue
        x, z = float(center[0]), float(center[1])
        radius = float(entry.get("radius", 0.0) or 0.0)
        fallback = radius * 2.0 if radius > 0.0 else DEFAULT_LAKE_SIZE
        lakes.append(
            Lake(
                x,
                z,
                float(entry.get("width") or fallback),
                float(entry.get("depth") or fallback),
                float(entry.get("rotation", 0.0) or 0.0),
                str(entry.get("shape", "natural")),
                x if world_space else (x - half_width) * tile,
                z if world_space else (z - half_height) * tile,
                bool(entry.get("calm")) and str(entry.get("shape", "")) == "basin",
            )
        )
    return lakes


@lru_cache(maxsize=1)
def river_ribbon_shape() -> dict[str, tuple[float, ...]]:
    """`k_river_ribbon_shape`, every field as the header writes it."""
    source = RIBBON_HEADER.read_text(encoding="utf-8")
    start = source.index("k_river_ribbon_shape{")
    fields = re.findall(
        r"\.(\w+) = (\{[^}]*\}|[^,]*),", source[start : source.index("};", start)]
    )
    return {
        name: tuple(float(value) for value in re.findall(r"[\d.]+", values))
        for name, values in fields
    }


def value_noise(x: float, z: float) -> float:
    """`Render::Ground::value_noise` from game/map/scatter/value_noise.h."""

    def corner(cx: int, cz: int) -> float:
        h = (cx * 73856093 ^ cz * 19349663) & 0xFFFFFFFF
        h = (h ^ h >> 17) * 0xED5AD4BB & 0xFFFFFFFF
        h = (h ^ h >> 11) * 0xAC4C1B51 & 0xFFFFFFFF
        h = (h ^ h >> 15) * 0x31848BAB & 0xFFFFFFFF
        return ((h ^ h >> 14) >> 8) / 0xFFFFFF

    x0, z0 = math.floor(x), math.floor(z)
    tx, tz = x - x0, z - z0
    near = corner(x0, z0) * (1.0 - tx) + corner(x0 + 1, z0) * tx
    far = corner(x0, z0 + 1) * (1.0 - tx) + corner(x0 + 1, z0 + 1) * tx
    return near * (1.0 - tz) + far * tz


class DrawnReach:
    """One straight piece of a river with its banks where the engine draws them.

    World metres. The water wanders off the authored line and swells and narrows,
    `sample_ribbon_cross_section` in game/map/river_ribbon.h.
    """

    SECTION_SPACING = 0.5

    def __init__(self, start: list[float], end: list[float], width: float):
        self.start = start
        self.end = end
        self.width = width
        self.length = math.hypot(end[0] - start[0], end[1] - start[1])
        self.axis = (
            (end[0] - start[0]) / self.length,
            (end[1] - start[1]) / self.length,
        )
        self._sections: dict[int, tuple[float, float]] = {}

    def _measure(self, along: float) -> tuple[float, float]:
        shape = river_ribbon_shape()
        t = min(1.0, max(0.0, along / self.length))
        x = self.start[0] + self.axis[0] * self.length * t
        z = self.start[1] + self.axis[1] * self.length * t
        weights = shape["edge_noise_weights"]
        ripple = sum(
            value_noise(x * frequency, z * frequency) * weight
            for frequency, weight in zip(
                shape["edge_noise_frequencies"], weights, strict=True
            )
        )
        ripple = ripple / sum(weights) * 2.0 - 1.0
        bend = value_noise(
            t * shape["meander_frequency"][0],
            self.length * shape["meander_length_scale"][0],
        )
        offset = (
            (bend * 2.0 - 1.0)
            * self.width
            * shape["meander_amplitude"][0]
            * math.sin(math.pi * t)
        )
        half = self.width * 0.5 * shape["width_scale"][0]
        return offset, half + ripple * half * shape["width_variation_scale"][0]

    def section(self, along: float) -> tuple[float, float]:
        """The water's middle, off the authored line, and its half width."""
        place = min(self.length, max(0.0, along)) / self.SECTION_SPACING
        index = math.floor(place)
        for step in (index, index + 1):
            if step not in self._sections:
                self._sections[step] = self._measure(step * self.SECTION_SPACING)
        (offset, half), (next_offset, next_half) = (
            self._sections[index],
            self._sections[index + 1],
        )
        share = place - index
        return (
            offset + (next_offset - offset) * share,
            half + (next_half - half) * share,
        )

    def locate(self, x: float, z: float) -> tuple[float, float]:
        """How far along the authored line a point lies, and how far off it."""
        dx, dz = x - self.start[0], z - self.start[1]
        return (
            dx * self.axis[0] + dz * self.axis[1],
            dz * self.axis[0] - dx * self.axis[1],
        )

    def covers(self, x: float, z: float) -> bool:
        """`drawn_water_level_at` in game/map/bridge_geometry.h."""
        along, across = self.locate(x, z)
        offset, half = self.section(along)
        beyond = along - min(self.length, max(0.0, along))
        return math.hypot(beyond, across - offset) <= half


def world_frame(
    map_data: dict,
) -> tuple[Callable[[list[float]], list[float]], Callable[[list[float]], list[float]]]:
    """From authored coordinates to world metres, and back."""
    if str(map_data.get("coord_system", "grid")).lower() == "world":
        return (lambda point: [*point[:2]],) * 2
    grid = map_data["grid"]
    tile = float(grid.get("tile_size", 1.0))
    middle = [float(grid[side]) * 0.5 - 0.5 for side in ("width", "height")]
    return (
        lambda point: [(p - m) * tile for p, m in zip(point, middle, strict=False)],
        lambda point: [p / tile + m for p, m in zip(point, middle, strict=False)],
    )


DEFAULT_RIVER_WIDTH = 2.0


def drawn_reaches(map_data: dict) -> list[DrawnReach]:
    """Every river of a map, piece by piece, in world metres."""
    to_world, _ = world_frame(map_data)
    return [
        DrawnReach(start, end, float(river.get("width", DEFAULT_RIVER_WIDTH)))
        for river in map_data.get("rivers") or []
        for start, end in pairwise(map(to_world, river_points(river)))
        if math.dist(start, end) >= 0.01
    ]
