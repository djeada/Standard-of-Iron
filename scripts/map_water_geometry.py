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
