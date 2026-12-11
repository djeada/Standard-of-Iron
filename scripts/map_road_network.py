#!/usr/bin/env python3
"""Roads routed over the ground the engine builds, from one place to another.

A road plan names places -- a camp, a hamlet, a bridge, the edge of a wood --
and this module finds the way between them on the heightfield dumped by
``tools/terrain_probe``: never over ground a body cannot stand on, never across
water except on a bridge deck or a ford, round buildings, and preferably round
props and steep ground.

``scripts/author-map-roads.py`` writes the result into a map and
``scripts/audit-map-roads.py`` checks any map against the same ground.

All coordinates are authored grid coordinates: x grows east, z grows south.
"""

from __future__ import annotations

import hashlib
import heapq
import importlib.util
import math
import sys
from dataclasses import dataclass, field
from itertools import pairwise
from pathlib import Path

SCRIPTS = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPTS))

from map_surface_field import SurfaceField  # noqa: E402


def _load_placement_audit():
    spec = importlib.util.spec_from_file_location(
        "fix_map_prop_overlaps", SCRIPTS / "fix-map-prop-overlaps.py"
    )
    module = importlib.util.module_from_spec(spec)
    sys.modules.setdefault(spec.name, module)
    spec.loader.exec_module(module)
    return module


placement = _load_placement_audit()

Point = tuple[float, float]

RANK_WIDTH = {"highway": 4.0, "road": 3.2, "track": 2.6}

EDGE_CLEARANCE = 0.8
BUILDING_CLEARANCE = 0.9
MAX_GRADE = 0.42
RAMP_GRADE = 2.2
APPROACH_REACH = 10.0
APPROACH_STRAIGHT = 6.0
HUB_MERGE_REACH = 18.0
EDGE_INSET = 1.0
CROSSING_PLACES = ("bridge", "ford", "over")

COMPASS = {
    "north": (0.0, -1.0),
    "south": (0.0, 1.0),
    "east": (1.0, 0.0),
    "west": (-1.0, 0.0),
    "northeast": (0.707, -0.707),
    "northwest": (-0.707, -0.707),
    "southeast": (0.707, 0.707),
    "southwest": (-0.707, 0.707),
}

NEIGHBOURS = (
    (1, 0, 1.0),
    (-1, 0, 1.0),
    (0, 1, 1.0),
    (0, -1, 1.0),
    (1, 1, math.sqrt(2.0)),
    (1, -1, math.sqrt(2.0)),
    (-1, 1, math.sqrt(2.0)),
    (-1, -1, math.sqrt(2.0)),
)


class RoutingError(RuntimeError):
    """A plan asks for a road the ground cannot carry."""


def distance(a: Point, b: Point) -> float:
    return math.hypot(a[0] - b[0], a[1] - b[1])


def lerp(a: Point, b: Point, t: float) -> Point:
    return a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t


def project_on_segment(point: Point, a: Point, b: Point) -> Point:
    dx, dz = b[0] - a[0], b[1] - a[1]
    length_sq = dx * dx + dz * dz
    if length_sq <= 1e-9:
        return a
    t = ((point[0] - a[0]) * dx + (point[1] - a[1]) * dz) / length_sq
    return lerp(a, b, min(1.0, max(0.0, t)))


def distance_to_polyline(point: Point, line: list[Point]) -> float:
    if len(line) == 1:
        return distance(point, line[0])
    return min(
        distance(point, project_on_segment(point, a, b)) for a, b in pairwise(line)
    )


def closest_on_polyline(point: Point, line: list[Point]) -> Point:
    return min(
        (project_on_segment(point, a, b) for a, b in pairwise(line)),
        key=lambda candidate: distance(point, candidate),
    )


def samples_along(line: list[Point], step: float = 0.5):
    for a, b in pairwise(line):
        length = distance(a, b)
        count = max(1, math.ceil(length / step))
        for index in range(count + 1):
            yield lerp(a, b, index / count)


def polyline_length(line: list[Point]) -> float:
    return sum(distance(a, b) for a, b in pairwise(line))


def road_line(road: dict) -> list[Point]:
    return [(p[0], p[1]) for p in placement.road_points(road)]


def crossing_ends(crossing: dict) -> tuple[Point, Point]:
    """The two banks a bridge deck or a ford joins."""
    if "start" in crossing and "end" in crossing:
        return tuple(crossing["start"][:2]), tuple(crossing["end"][:2])
    raise RoutingError(f"{crossing.get('id')} has no start and end")


@dataclass
class Crossing:
    id: str
    kind: str
    start: Point
    end: Point
    width: float

    @property
    def centre(self) -> Point:
        return lerp(self.start, self.end, 0.5)

    @property
    def axis(self) -> Point:
        length = max(distance(self.start, self.end), 1e-6)
        return (
            (self.end[0] - self.start[0]) / length,
            (self.end[1] - self.start[1]) / length,
        )

    def covers(self, point: Point, along_pad: float, across: float) -> bool:
        ux, uz = self.axis
        dx, dz = point[0] - self.start[0], point[1] - self.start[1]
        along = dx * ux + dz * uz
        side = abs(dz * ux - dx * uz)
        return (
            -along_pad <= along <= distance(self.start, self.end) + along_pad
            and side <= across
        )


def river_direction_at(map_data: dict, point: Point) -> Point:
    best = None
    best_distance = math.inf
    for river in map_data.get("rivers") or []:
        line = [(p[0], p[1]) for p in placement.river_points(river)]
        for a, b in pairwise(line):
            gap = distance(point, project_on_segment(point, a, b))
            if gap < best_distance and distance(a, b) > 1e-6:
                best_distance = gap
                best = ((b[0] - a[0]) / distance(a, b), (b[1] - a[1]) / distance(a, b))
    return best or (0.0, 1.0)


def map_crossings(map_data: dict) -> dict[str, Crossing]:
    crossings: dict[str, Crossing] = {}
    for index, bridge in enumerate(map_data.get("bridges") or []):
        start, end = crossing_ends(bridge)
        key = str(bridge.get("id") or f"bridge_{index}")
        crossings[key] = Crossing(
            key, "bridge", start, end, float(bridge.get("width", 8.0))
        )
    for index, ford in enumerate(map_data.get("fords") or []):
        key = str(ford.get("id") or f"ford_{index}")
        if "start" in ford and "end" in ford:
            start, end = crossing_ends(ford)
        else:
            centre = (float(ford["position"][0]), float(ford["position"][-1]))
            flow = river_direction_at(map_data, centre)
            across = (flow[1], -flow[0])
            if across[0] < 0:
                across = (-across[0], -across[1])
            half = float(ford.get("length", 12.0)) * 0.5
            start = (centre[0] - across[0] * half, centre[1] - across[1] * half)
            end = (centre[0] + across[0] * half, centre[1] + across[1] * half)
        crossings[key] = Crossing(
            key, "ford", start, end, float(ford.get("width", 8.0))
        )
    return crossings


@dataclass
class Road:
    id: str
    width: float
    points: list[Point]
    fixed: set[int] = field(default_factory=set)
    hubs: tuple[str, ...] = ()


class RoadGround:
    """One map as a router sees it: where a road of a given width may lie."""

    def __init__(self, map_data: dict, surface: SurfaceField, name: str):
        self.map = map_data
        self.surface = surface
        self.width = surface.width
        self.height = surface.height
        cells = self.width * self.height
        self.walkable = surface.walkable
        self.crossings = map_crossings(map_data)
        self.edge_distance = self._distance_to_unwalkable()
        self.building_distance = [math.inf] * cells
        self.prop_distance = [math.inf] * cells
        self.prop_weight = [0.0] * cells
        self.forest_cost = [0.0] * cells
        self.road_distance = [math.inf] * cells
        self.reserved = bytearray(cells)
        self.shared: Symmetry | None = None
        self._images: dict[int, tuple[int, ...]] = {}
        self._stamp_bodies(placement.collect(map_data, name))
        self._stamp_forests()
        self._reserve_crossings()

    def _distance_to_unwalkable(self) -> list[float]:
        width, height = self.width, self.height
        far = 1e9
        field_ = [0.0 if not self.walkable[i] else far for i in range(width * height)]
        diagonal = math.sqrt(2.0)
        for forward in (True, False):
            rows = range(height) if forward else range(height - 1, -1, -1)
            columns = range(width) if forward else range(width - 1, -1, -1)
            step = -1 if forward else 1
            for z in rows:
                for x in columns:
                    index = z * width + x
                    best = field_[index]
                    if best == 0.0:
                        continue
                    if 0 <= x + step < width:
                        best = min(best, field_[index + step] + 1.0)
                    if 0 <= z + step < height:
                        row = index + step * width
                        best = min(best, field_[row] + 1.0)
                        if x > 0:
                            best = min(best, field_[row - 1] + diagonal)
                        if x + 1 < width:
                            best = min(best, field_[row + 1] + diagonal)
                    field_[index] = best
        return field_

    def cells_near(self, x: float, z: float, reach: float):
        for cz in range(
            max(0, int(math.floor(z - reach))),
            min(self.height - 1, int(math.ceil(z + reach))) + 1,
        ):
            for cx in range(
                max(0, int(math.floor(x - reach))),
                min(self.width - 1, int(math.ceil(x + reach))) + 1,
            ):
                yield cx, cz, cz * self.width + cx

    def _stamp_bodies(self, bodies) -> None:
        for body in bodies:
            if body.kind == "spawn" or body.body_type == "plant":
                continue
            solid = body.kind == "structure"
            reach = body.radius + 5.0
            cosine, sine = math.cos(body.rotation), math.sin(body.rotation)
            for cx, cz, index in self.cells_near(body.x, body.z, reach):
                dx, dz = cx - body.x, cz - body.z
                local_x = dx * cosine + dz * sine
                local_z = -dx * sine + dz * cosine
                gap = math.hypot(
                    max(abs(local_x) - body.half_x, 0.0),
                    max(abs(local_z) - body.half_z, 0.0),
                )
                if solid:
                    self.building_distance[index] = min(
                        self.building_distance[index], gap
                    )
                elif gap < self.prop_distance[index]:
                    self.prop_distance[index] = gap
                    self.prop_weight[index] = (
                        6.0 if body.body_type.endswith("_tree") else 30.0
                    )

    def _stamp_forests(self) -> None:
        for forest in self.map.get("forests") or []:
            radius = float(forest["radius"])
            for cx, cz, index in self.cells_near(forest["x"], forest["z"], radius):
                if math.hypot(cx - forest["x"], cz - forest["z"]) <= radius:
                    self.forest_cost[index] = 0.45

    def _reserve_crossings(self) -> None:
        """Only a road that was sent over a crossing may set foot on it."""
        for crossing in self.crossings.values():
            reach = distance(crossing.start, crossing.end) + crossing.width
            for cx, cz, index in self.cells_near(*crossing.centre, reach):
                if crossing.covers((cx, cz), 3.0, crossing.width * 0.5 + 2.0):
                    self.reserved[index] = 1

    def index_of(self, point: Point) -> int:
        x = min(max(int(round(point[0])), 0), self.width - 1)
        z = min(max(int(round(point[1])), 0), self.height - 1)
        return z * self.width + x

    def share_with(self, symmetry: Symmetry | None) -> None:
        """While set, ground counts as open only if its twins are open too."""
        self.shared = symmetry
        self._images = {}

    def images(self, index: int) -> tuple[int, ...]:
        found = self._images.get(index)
        if found is None:
            at = self.point_of(index)
            found = tuple(
                self.index_of(self.shared.apply(at, copy))
                for copy in range(1, self.shared.copies)
            )
            self._images[index] = found
        return found

    def blocked(self, index: int, width: float) -> bool:
        if self.shared is not None and any(
            self._blocked_here(image, width) for image in self.images(index)
        ):
            return True
        return self._blocked_here(index, width)

    def _blocked_here(self, index: int, width: float) -> bool:
        half = width * 0.5
        return (
            not self.walkable[index]
            or self.edge_distance[index] < half + EDGE_CLEARANCE
            or self.building_distance[index] < half + BUILDING_CLEARANCE
            or bool(self.reserved[index])
        )

    def open_at(self, point: Point, width: float) -> bool:
        x, z = point
        if not (-0.5 <= x <= self.width - 0.5 and -0.5 <= z <= self.height - 0.5):
            return False
        return not self.blocked(self.index_of(point), width)

    def line_open(self, a: Point, b: Point, width: float) -> bool:
        return all(self.open_at(p, width) for p in samples_along([a, b]))

    def line_clear_of_props(self, a: Point, b: Point, width: float) -> bool:
        reach = width * 0.5 + 0.5
        for sample in samples_along([a, b]):
            index = self.index_of(sample)
            if self.prop_distance[index] < reach:
                return False
            if self.shared is not None and any(
                self.prop_distance[image] < reach for image in self.images(index)
            ):
                return False
        return True

    def cell_cost(self, index: int, width: float) -> float:
        margin = self.edge_distance[index] - width * 0.5
        cost = 1.0 + self.forest_cost[index]
        if self.prop_distance[index] < width * 0.5 + 0.9:
            cost += self.prop_weight[index]
        if self.shared is not None:
            cost += max(
                (
                    self.prop_weight[image]
                    for image in self.images(index)
                    if self.prop_distance[image] < width * 0.5 + 0.9
                ),
                default=0.0,
            )
        if margin < 4.0:
            cost += 0.5 * (4.0 - margin)
        near = self.road_distance[index]
        if 3.0 < near < 11.0:
            cost += 1.4 * (1.0 - (near - 3.0) / 8.0)
        return cost

    def lay(self, road: Road) -> None:
        for sample in samples_along(road.points, 1.0):
            for cx, cz, index in self.cells_near(*sample, 11.0):
                gap = math.hypot(cx - sample[0], cz - sample[1])
                if gap < self.road_distance[index]:
                    self.road_distance[index] = gap

    def nearest_open(self, point: Point, width: float, reach: float = 16.0) -> Point:
        if self.open_at(point, width):
            return point
        best = None
        best_distance = math.inf
        for cx, cz, index in self.cells_near(*point, reach):
            if not self.blocked(index, width):
                gap = math.hypot(cx - point[0], cz - point[1])
                if gap < best_distance:
                    best, best_distance = (float(cx), float(cz)), gap
        if best is None:
            raise RoutingError(
                f"no open ground within {reach} of ({point[0]:.1f}, {point[1]:.1f})"
            )
        return best

    def search(
        self,
        sources: dict[int, float],
        goals: set[int],
        aim: Point | None,
        width: float,
    ) -> list[int]:
        """Cheapest walk from any source cell to any goal cell."""
        grid_width, heights = self.width, self.surface.heights
        entrances = self.surface.entrances
        best = dict(sources)
        parent: dict[int, int] = {}
        queue: list[tuple[float, float, int]] = []
        quiet = set(goals) | set(sources)

        def remaining(index: int) -> float:
            if aim is None:
                return 0.0
            z, x = divmod(index, grid_width)
            return max(0.0, math.hypot(x - aim[0], z - aim[1]) - 12.0)

        for index, cost in sources.items():
            heapq.heappush(queue, (cost + remaining(index), cost, index))
        while queue:
            _, cost, index = heapq.heappop(queue)
            if cost > best.get(index, math.inf):
                continue
            if index in goals:
                path = [index]
                while index in parent:
                    index = parent[index]
                    path.append(index)
                return path[::-1]
            z, x = divmod(index, grid_width)
            for dx, dz, step in NEIGHBOURS:
                nx, nz = x + dx, z + dz
                if not (0 <= nx < grid_width and 0 <= nz < self.height):
                    continue
                other = nz * grid_width + nx
                if self.blocked(other, width) and other not in quiet:
                    continue
                grade = abs(heights[other] - heights[index]) / step
                if grade > MAX_GRADE and (
                    grade > RAMP_GRADE or not (entrances[other] or entrances[index])
                ):
                    continue
                if self.shared is not None and not self.gentle(
                    self.point_of(index), self.point_of(other)
                ):
                    continue
                total = cost + step * (self.cell_cost(other, width) + 5.0 * grade)
                if total < best.get(other, math.inf):
                    best[other] = total
                    parent[other] = index
                    heapq.heappush(queue, (total + remaining(other), total, other))
        raise RoutingError("no way over this ground")

    def point_of(self, index: int) -> Point:
        z, x = divmod(index, self.width)
        return float(x), float(z)

    def line_cost(self, a: Point, b: Point, width: float) -> float:
        total = 0.0
        previous = a
        for sample in samples_along([a, b], 1.0):
            total += distance(previous, sample) * self.cell_cost(
                self.index_of(sample), width
            )
            previous = sample
        return total

    def gentle(self, a: Point, b: Point) -> bool:
        copies = range(self.shared.copies) if self.shared is not None else (0,)
        return all(
            self._gentle_here(
                a if n == 0 else self.shared.apply(a, n),
                b if n == 0 else self.shared.apply(b, n),
            )
            for n in copies
        )

    def _gentle_here(self, a: Point, b: Point) -> bool:
        previous = None
        for sample in samples_along([a, b], 1.0):
            here = self.surface.height_at(*sample)
            if previous is not None:
                gap = distance(previous[0], sample)
                limit = (
                    RAMP_GRADE if self.surface.is_hill_entrance(*sample) else MAX_GRADE
                )
                if gap > 0.2 and abs(here - previous[1]) / gap > limit:
                    return False
            previous = (sample, here)
        return True

    def passable_line(self, a: Point, b: Point, width: float) -> bool:
        return (
            self.line_open(a, b, width)
            and self.line_clear_of_props(a, b, width)
            and self.gentle(a, b)
        )

    def straighten(self, path: list[Point], width: float) -> list[Point]:
        costs = [0.0]
        for a, b in pairwise(path):
            costs.append(costs[-1] + self.line_cost(a, b, width))
        out = [path[0]]
        index = 0
        while index < len(path) - 1:
            chosen = index + 1
            probe = min(len(path) - 1, index + 60)
            while probe > index + 1:
                a, b = path[index], path[probe]
                if self.passable_line(a, b, width) and self.line_cost(
                    a, b, width
                ) <= 1.04 * (costs[probe] - costs[index]):
                    chosen = probe
                    break
                probe -= 2 if probe - index > 12 else 1
            out.append(path[chosen])
            index = chosen
        return out

    def meander(self, path: list[Point], width: float, seed: str) -> list[Point]:
        """Nothing laid by feet runs dead straight for a hundred paces."""
        digest = hashlib.sha256(seed.encode()).digest()
        sign = 1.0 if digest[0] & 1 else -1.0
        out = [path[0]]
        for a, b in pairwise(path):
            length = distance(a, b)
            if length >= 30.0:
                bends = max(1, int(length // 36.0))
                amplitude = min(2.4, length * 0.045)
                normal = (-(b[1] - a[1]) / length, (b[0] - a[0]) / length)
                trial = [a]
                for k in range(1, bends * 3):
                    t = k / (bends * 3)
                    swing = sign * amplitude * math.sin(math.pi * bends * t)
                    base = lerp(a, b, t)
                    trial.append(
                        (base[0] + normal[0] * swing, base[1] + normal[1] * swing)
                    )
                trial.append(b)
                if all(self.passable_line(p, q, width) for p, q in pairwise(trial)):
                    out.extend(trial[1:])
                    sign = -sign
                    continue
            out.append(b)
        return out

    def round_corners(
        self, points: list[Point], fixed: set[int], width: float, reach: float
    ) -> tuple[list[Point], set[int]]:
        out: list[Point] = [points[0]]
        kept: set[int] = {0} if 0 in fixed else set()
        for index in range(1, len(points) - 1):
            a, v, b = points[index - 1], points[index], points[index + 1]
            if index not in fixed:
                reach_a = min(reach, distance(a, v) * 0.48)
                reach_b = min(reach, distance(v, b) * 0.48)
                if reach_a > 0.6 and reach_b > 0.6:
                    p0 = lerp(v, a, reach_a / distance(a, v))
                    p2 = lerp(v, b, reach_b / distance(v, b))
                    curve = [
                        lerp(lerp(p0, v, t), lerp(v, p2, t), t)
                        for t in (0.0, 0.25, 0.5, 0.75, 1.0)
                    ]
                    chain = [out[-1], *curve]
                    if all(self.passable_line(p, q, width) for p, q in pairwise(chain)):
                        out.extend(curve)
                        continue
            if index in fixed:
                kept.add(len(out))
            out.append(v)
        if len(points) - 1 in fixed:
            kept.add(len(out))
        out.append(points[-1])
        return out, kept


def simplify(
    points: list[Point], fixed: set[int], tolerance: float
) -> tuple[list[Point], set[int]]:
    keep = {0, len(points) - 1} | fixed
    anchors = sorted(keep)
    stack = list(pairwise(anchors))
    while stack:
        first, last = stack.pop()
        worst, worst_index = 0.0, None
        for index in range(first + 1, last):
            gap = distance(
                points[index],
                project_on_segment(points[index], points[first], points[last]),
            )
            if gap > worst:
                worst, worst_index = gap, index
        if worst_index is not None and worst > tolerance:
            keep.add(worst_index)
            stack += [(first, worst_index), (worst_index, last)]
    order = sorted(keep)
    out = [points[i] for i in order]
    return out, {n for n, i in enumerate(order) if i in fixed}


@dataclass
class Anchor:
    """One end of a leg: the cells it may start or finish on."""

    label: str
    cells: dict[int, float]
    aim: Point | None
    exact: Point | None = None
    join: str | None = None


class Router:
    def __init__(self, ground: RoadGround):
        self.ground = ground
        self.map = ground.map
        self.roads: dict[str, Road] = {}
        self.hubs: dict[str, Point] = {}
        self.twins: Twins | None = None

    def _entry(self, section: str, key: str) -> dict:
        for entry in self.map.get(section) or []:
            if str(entry.get("id") or entry.get("landmark") or "") == key:
                return entry
        raise RoutingError(f"the map has no {section[:-1]} called {key}")

    def structure_hub(self, spec: str, width: float) -> Point:
        key, _, side = spec.partition("@")
        entry = self._entry("structures", key)
        at = (float(entry["x"]), float(entry["z"]))
        body = placement.building_body(entry["type"])
        if side:
            direction = COMPASS[side]
        else:
            centre = (self.ground.width * 0.5, self.ground.height * 0.5)
            length = max(distance(at, centre), 1e-6)
            direction = ((centre[0] - at[0]) / length, (centre[1] - at[1]) / length)
        reach = max(body.width, body.depth) * 0.5 + width * 0.5 + 1.8
        return self.ground.nearest_open(
            (at[0] + direction[0] * reach, at[1] + direction[1] * reach), width
        )

    def landmark_hub(self, spec: str, width: float) -> Point:
        key, _, side = spec.partition("@")
        entry = self._entry("landmarks", key)
        at = (float(entry["x"]), float(entry["z"]))
        direction = COMPASS[side or entry.get("facing", "south")]
        return self.ground.nearest_open(
            (at[0] + direction[0] * 7.0, at[1] + direction[1] * 7.0), width
        )

    def _mirror_hub(self, label: str, width: float) -> None:
        """Every twin of a place gets the same doorstep, turned with it."""
        if self.twins is None:
            return
        symmetry = self.twins.symmetry
        for copy in range(1, symmetry.copies):
            try:
                other = self.twins.place(label, copy, {})
                spot = self.ground.nearest_open(
                    symmetry.apply(self.hubs[label], copy), width
                )
            except RoutingError:
                continue
            self.hubs.setdefault(other.partition("@")[0], spot)

    def _hub_anchor(self, label: str, hub: Point, width: float) -> Anchor:
        ground = self.ground
        cells = {ground.index_of(hub): 0.0}
        for road in self.roads.values():
            if label not in road.hubs:
                continue
            for sample in samples_along(road.points, 1.0):
                away = distance(sample, hub)
                index = ground.index_of(sample)
                if away <= HUB_MERGE_REACH and not ground.blocked(index, width):
                    cells.setdefault(index, 4.0 + away * 1.6)
        return Anchor(label, cells, hub, exact=hub)

    def anchor(self, spec: str, width: float) -> Anchor:
        ground = self.ground
        kind, _, rest = spec.partition(":")
        if kind in ("structure", "landmark"):
            label = f"{kind}:{rest.partition('@')[0]}"
            if label not in self.hubs:
                resolve = (
                    self.structure_hub if kind == "structure" else self.landmark_hub
                )
                self.hubs[label] = resolve(rest, width)
                self._mirror_hub(label, width)
            return self._hub_anchor(label, self.hubs[label], width)
        if kind == "point":
            x, z = (float(v) for v in rest.split(","))
            point = ground.nearest_open((x, z), width)
            return Anchor(spec, {ground.index_of(point): 0.0}, point, exact=point)
        if kind == "edge":
            side, _, along = rest.partition("@")
            offset = float(along)
            point = {
                "north": (offset, EDGE_INSET),
                "south": (offset, ground.height - 1 - EDGE_INSET),
                "west": (EDGE_INSET, offset),
                "east": (ground.width - 1 - EDGE_INSET, offset),
            }[side]
            point = ground.nearest_open(point, width)
            return Anchor(spec, {ground.index_of(point): 0.0}, point, exact=point)
        if kind == "forest":
            entry = self._entry("forests", rest)
            radius = float(entry["radius"])
            cells = {}
            for cx, cz, index in ground.cells_near(entry["x"], entry["z"], radius):
                away = math.hypot(cx - entry["x"], cz - entry["z"])
                if 0.55 * radius <= away <= 0.75 * radius and not ground.blocked(
                    index, width
                ):
                    cells[index] = 0.0
            if not cells:
                raise RoutingError(f"{rest} has no open edge")
            return Anchor(spec, cells, (entry["x"], entry["z"]))
        if kind == "road":
            key, _, near = rest.partition("@")
            if key not in self.roads:
                raise RoutingError(f"{spec} is joined before it is laid")
            around = tuple(float(v) for v in near.split(",")) if near else None
            cells = {}
            for sample in samples_along(self.roads[key].points, 0.7):
                index = ground.index_of(sample)
                if ground.blocked(index, width):
                    continue
                if around is None or distance(sample, around) <= 14.0:
                    cells[index] = 0.0
            if not cells:
                raise RoutingError(f"{spec} has no ground to join on")
            return Anchor(spec, cells, around, join=key)
        raise RoutingError(f"unknown place {spec}")

    def leg(self, start: Anchor, goal: Anchor, width: float, seed: str) -> list[Point]:
        ground = self.ground
        path = ground.search(start.cells, set(goal.cells), goal.aim, width)
        points = [ground.point_of(index) for index in path]
        for anchor, end in ((start, 0), (goal, -1)):
            if anchor.join is not None:
                points[end] = closest_on_polyline(
                    points[end], self.roads[anchor.join].points
                )
            elif anchor.exact is not None:
                if distance(points[end], anchor.exact) < 1.5:
                    points[end] = anchor.exact
                elif anchor.label in self.hubs:
                    points[end] = min(
                        (
                            closest_on_polyline(points[end], road.points)
                            for road in self.roads.values()
                            if anchor.label in road.hubs
                        ),
                        key=lambda candidate: distance(candidate, points[end]),
                    )
        if len(points) < 2:
            raise RoutingError(f"{start.label} and {goal.label} are the same spot")
        straight = ground.straighten(points, width)
        return ground.meander(straight, width, seed)

    def crossing_run(
        self, crossing: Crossing, coming_from: Point, width: float
    ) -> list[Point]:
        """Straight on to the deck, over it, and straight off the far end."""
        a, b = crossing.start, crossing.end
        ux, uz = crossing.axis
        if distance(coming_from, b) < distance(coming_from, a):
            a, b, ux, uz = b, a, -ux, -uz

        def out(point: Point, sign: float, reach: float) -> Point:
            return point[0] + sign * ux * reach, point[1] + sign * uz * reach

        return [
            out(a, -1.0, APPROACH_REACH),
            out(a, -1.0, APPROACH_STRAIGHT),
            a,
            b,
            out(b, 1.0, APPROACH_STRAIGHT),
            out(b, 1.0, APPROACH_REACH),
        ]

    def _aim_of(self, spec: str) -> Point:
        kind, _, rest = spec.partition(":")
        if kind in CROSSING_PLACES:
            return self.ground.crossings[rest].centre
        if kind == "point":
            return tuple(float(v) for v in rest.split(","))
        if kind == "edge":
            side, _, along = rest.partition("@")
            offset = float(along)
            return {
                "north": (offset, 0.0),
                "south": (offset, self.ground.height - 1.0),
                "west": (0.0, offset),
                "east": (self.ground.width - 1.0, offset),
            }[side]
        if kind == "road":
            key, _, near = rest.partition("@")
            if near:
                return tuple(float(v) for v in near.split(","))
            line = self.roads[key].points
            return line[len(line) // 2]
        section = {
            "structure": "structures",
            "landmark": "landmarks",
            "forest": "forests",
        }[kind]
        entry = self._entry(section, rest.partition("@")[0])
        return float(entry["x"]), float(entry["z"])

    def route(self, road_id: str, width: float, places: list[str]) -> Road:
        ground = self.ground
        points: list[Point] = []
        fixed: set[int] = set()
        pending: Anchor | None = None
        hubs: list[str] = []

        def append(chunk: list[Point]) -> None:
            if points and distance(points[-1], chunk[0]) < 0.75:
                chunk = chunk[1:]
            points.extend(chunk)

        for position, spec in enumerate(places):
            kind, _, rest = spec.partition(":")
            seed = f"{road_id}/{position}"
            if kind in CROSSING_PLACES:
                crossing = ground.crossings.get(rest)
                if crossing is None:
                    raise RoutingError(f"the map has no {kind} called {rest}")
                if position == 0:
                    toward = self._aim_of(places[1])
                    run = self.crossing_run(crossing, toward, width)[::-1]
                    run = run[3:]
                else:
                    came = points[-1] if points else pending.aim
                    run = self.crossing_run(crossing, came, width)
                for point in run[:1] + run[-1:]:
                    if not ground.open_at(point, width):
                        index = ground.index_of(point)
                        if not ground.walkable[index]:
                            raise RoutingError(f"{rest} has no dry approach")
                if position > 0:
                    outer = run[0]
                    outer_cell = ground.index_of(ground.nearest_open(outer, width, 5.0))
                    goal = Anchor(spec, {outer_cell: 0.0}, outer, exact=outer)
                    start = pending or Anchor(
                        "leg",
                        {ground.index_of(points[-1]): 0.0},
                        points[-1],
                        points[-1],
                    )
                    leg = self.leg(start, goal, width, seed)
                    leg[-1] = outer
                    append(leg)
                    if position == len(places) - 1:
                        run = run[:4] if kind == "over" else run[:3]
                first = len(points)
                append(run)
                core = [
                    point
                    for point in run
                    if min(
                        distance(point, crossing.start), distance(point, crossing.end)
                    )
                    <= APPROACH_STRAIGHT + 0.1
                ]
                for index in range(max(0, first - 1), len(points)):
                    if any(distance(points[index], point) < 0.8 for point in core):
                        fixed.add(index)
                pending = None
                continue
            anchor = self.anchor(spec, width)
            if kind in ("structure", "landmark"):
                hubs.append(anchor.label)
            if position == 0:
                pending = anchor
                continue
            start = pending or Anchor(
                "leg",
                {ground.index_of(ground.nearest_open(points[-1], width, 6.0)): 0.0},
                points[-1],
                points[-1],
            )
            leg = self.leg(start, anchor, width, seed)
            if pending is None:
                leg[0] = points[-1]
            append(leg)
            pending = None

        points, fixed = simplify(points, fixed, 0.7)
        for reach in (11.0, 5.0):
            points, fixed = ground.round_corners(points, fixed, width, reach)
        points, fixed = simplify(points, fixed, 0.2)
        return Road(road_id, width, points, fixed, tuple(hubs))

    def add(self, road: Road) -> None:
        self.roads[road.id] = road
        self.ground.lay(road)

    def adopt_hubs(self, road: Road, places: list[str]) -> None:
        """Record which places a copied road serves."""
        road.hubs = tuple(
            spec.partition("@")[0]
            for spec in places
            if spec.startswith(("structure:", "landmark:"))
        )

    def road_open(self, road: Road) -> bool:
        """Whether a copied road still lies on ground that will carry it.

        Props are not ground: one under a copied road is moved aside later,
        which costs less than giving one start a longer road than another.
        """
        for a, b in pairwise(road.points):
            for sample in samples_along([a, b]):
                if any(
                    c.covers(sample, 5.0, c.width * 0.5)
                    for c in self.ground.crossings.values()
                ):
                    continue
                index = self.ground.index_of(sample)
                if (
                    not self.ground.walkable[index]
                    or self.ground.edge_distance[index] < road.width * 0.5
                    or self.ground.building_distance[index] < road.width * 0.5 + 0.3
                ):
                    return False
            if not self.ground.gentle(a, b):
                return False
        return True


@dataclass(frozen=True)
class Symmetry:
    kind: str
    centre: Point

    @property
    def copies(self) -> int:
        return {"none": 1, "mirror_x": 2, "rot180": 2, "rot90": 4, "rot60": 6}[
            self.kind
        ]

    def apply(self, point: Point, copy: int) -> Point:
        if copy == 0:
            return point
        cx, cz = self.centre
        dx, dz = point[0] - cx, point[1] - cz
        if self.kind == "mirror_x":
            return cx - dx, cz + dz
        angle = 2.0 * math.pi * copy / self.copies
        cosine, sine = math.cos(angle), math.sin(angle)
        return cx + dx * cosine - dz * sine, cz + dx * sine + dz * cosine

    def side(self, side: str, copy: int) -> str:
        direction = COMPASS[side]
        origin = self.apply(self.centre, copy)
        moved = self.apply(
            (self.centre[0] + direction[0], self.centre[1] + direction[1]), copy
        )
        turned = (moved[0] - origin[0], moved[1] - origin[1])
        return max(
            COMPASS, key=lambda k: COMPASS[k][0] * turned[0] + COMPASS[k][1] * turned[1]
        )


class Twins:
    """Rewrites a place name into its counterpart under the map's symmetry."""

    def __init__(self, router: Router, symmetry: Symmetry):
        self.router = router
        self.symmetry = symmetry

    def _nearest(self, entries, at: Point, what: str) -> str:
        best = min(
            entries, key=lambda item: distance((item[1], item[2]), at), default=None
        )
        if best is None or distance((best[1], best[2]), at) > 20.0:
            raise RoutingError(
                f"no {what} mirrors the one near ({at[0]:.1f}, {at[1]:.1f})"
            )
        return best[0]

    def place(self, spec: str, copy: int, road_names: dict[str, list[str]]) -> str:
        if copy == 0:
            kind, _, rest = spec.partition(":")
            if kind == "road":
                key, sep, near = rest.partition("@")
                return f"road:{road_names.get(key, [key])[0]}{sep}{near}"
            return spec
        symmetry, game_map = self.symmetry, self.router.map
        kind, _, rest = spec.partition(":")
        if kind == "point":
            x, z = symmetry.apply(tuple(float(v) for v in rest.split(",")), copy)
            return f"point:{x:.2f},{z:.2f}"
        if kind == "edge":
            side, _, along = rest.partition("@")
            at = self.router._aim_of(spec)
            moved = symmetry.apply(at, copy)
            new_side = symmetry.side(side, copy)
            offset = moved[0] if new_side in ("north", "south") else moved[1]
            return f"edge:{new_side}@{offset:.2f}"
        if kind in CROSSING_PLACES:
            crossing = self.router.ground.crossings[rest]
            at = symmetry.apply(crossing.centre, copy)
            entries = [
                (c.id, *c.centre)
                for c in self.router.ground.crossings.values()
                if c.kind == crossing.kind
            ]
            return f"{kind}:{self._nearest(entries, at, crossing.kind)}"
        if kind == "road":
            key, sep, near = rest.partition("@")
            if near:
                x, z = symmetry.apply(tuple(float(v) for v in near.split(",")), copy)
                near = f"{x:.2f},{z:.2f}"
            names = road_names[key]
            return f"road:{names[copy % len(names)]}{sep}{near}"
        section = {
            "structure": "structures",
            "landmark": "landmarks",
            "forest": "forests",
        }[kind]
        key, sep, side = rest.partition("@")
        at = symmetry.apply(self.router._aim_of(f"{kind}:{key}"), copy)
        entries = [
            (str(e.get("id") or e.get("landmark")), float(e["x"]), float(e["z"]))
            for e in game_map.get(section) or []
            if (e.get("id") or e.get("landmark")) and "x" in e
        ]
        other = self._nearest(entries, at, kind)
        if side:
            side = symmetry.side(side, copy)
        return f"{kind}:{other}{sep}{side}"


def route_plan(ground: RoadGround, plan: dict, log=lambda message: None) -> list[Road]:
    """Lay every route of a plan, and each of its twins, in authored order."""
    router = Router(ground)
    spec = plan.get("symmetry") or {"kind": "none", "centre": [0, 0]}
    symmetry = Symmetry(spec["kind"], tuple(spec["centre"]))
    twins = Twins(router, symmetry)
    router.twins = twins
    road_names: dict[str, list[str]] = {}

    for entry in plan["routes"]:
        key = entry["id"]
        width = RANK_WIDTH[entry["rank"]]
        if not str(entry.get("why", "")).strip():
            raise RoutingError(f"{key} does not say why it exists")
        places = [entry["from"], *entry.get("via", []), entry["to"]]
        copies = symmetry.copies if entry.get("twin", True) else 1
        names = [key] if copies == 1 else [f"{key}_{n + 1}" for n in range(copies)]
        road_names[key] = names
        original: Road | None = None
        for copy in range(copies):
            try:
                wanted = [twins.place(p, copy, road_names) for p in places]
                road = None
                if copy and original is not None:
                    road = _copy_road(router, symmetry, original, copy, names[copy])
                    if road is None:
                        log(f"{names[copy]}: the copy leaves open ground, rerouting")
                    elif not _meets_its_places(
                        router,
                        road,
                        wanted,
                        original,
                        [twins.place(p, 0, road_names) for p in places],
                    ):
                        road = None
                        log(f"{names[copy]}: the copy misses its places, rerouting")
                if road is None:
                    if copy == 0 and copies > 1:
                        road = _route_for_twins(
                            router, symmetry, names[0], width, wanted
                        )
                    else:
                        road = router.route(names[copy], width, wanted)
                else:
                    router.adopt_hubs(road, wanted)
            except RoutingError as error:
                raise RoutingError(f"{names[copy]}: {error}") from error
            original = original or road
            router.add(road)
            log(f"{road.id}: {polyline_length(road.points):.0f} m")
    return list(router.roads.values())


def _route_for_twins(
    router: Router, symmetry: Symmetry, name: str, width: float, places: list[str]
) -> Road:
    """Prefer a route every twin can follow, unless it costs a long way round."""
    before = dict(router.hubs)
    plain = router.route(name, width, places)
    plain_hubs = router.hubs
    router.hubs = dict(before)
    router.ground.share_with(symmetry)
    try:
        shared = router.route(name, width, places)
    except RoutingError:
        shared = None
    finally:
        router.ground.share_with(None)
    allowed = polyline_length(plain.points) * 1.15 + 6.0
    if shared is not None and polyline_length(shared.points) <= allowed:
        return shared
    router.hubs = plain_hubs
    return plain


def _copy_road(
    router: Router, symmetry: Symmetry, original: Road, copy: int, name: str
) -> Road | None:
    limit_x = router.ground.width - 1 - EDGE_INSET
    limit_z = router.ground.height - 1 - EDGE_INSET
    points = [
        (min(max(x, EDGE_INSET), limit_x), min(max(z, EDGE_INSET), limit_z))
        for x, z in (symmetry.apply(p, copy) for p in original.points)
    ]
    for index in original.fixed:
        for crossing in router.ground.crossings.values():
            for end in (crossing.start, crossing.end):
                if distance(points[index], end) < 1.2:
                    points[index] = end
    road = Road(name, original.width, points, set(original.fixed))
    return road if router.road_open(road) else None


def _meets_its_places(
    router: Router,
    road: Road,
    places: list[str],
    original: Road,
    originals: list[str],
) -> bool:
    """A copied road must still arrive where its twin places are."""
    for index in (0, -1):
        spec = places[index]
        if not spec.startswith(("structure:", "landmark:")):
            continue
        label = spec.partition("@")[0]
        end = road.points[index]
        source = router.hubs.get(originals[index].partition("@")[0])
        if source is not None and distance(original.points[index], source) <= 1.0:
            hub = router.hubs.get(label)
            if hub is not None and distance(end, hub) > 1.0:
                return False
        elif not any(
            distance_to_polyline(end, other.points) <= 1.0
            for other in router.roads.values()
        ):
            return False
    for position, spec in enumerate(places):
        kind, _, rest = spec.partition(":")
        if kind in CROSSING_PLACES:
            crossing = router.ground.crossings[rest]
            gaps = sorted(
                distance_to_polyline(end, road.points)
                for end in (crossing.start, crossing.end)
            )
            ends_here = position in (0, len(places) - 1) and kind != "over"
            if gaps[0 if ends_here else 1] > 0.9:
                return False
        elif kind == "structure":
            at = router._aim_of(f"structure:{rest.partition('@')[0]}")
            if distance_to_polyline(at, road.points) > 30.0:
                return False
        elif kind == "road":
            target = router.roads[rest.partition("@")[0]].points
            end = road.points[0] if spec == places[0] else road.points[-1]
            if distance_to_polyline(end, target) > 1.0:
                return False
    return True


def road_json(road: Road, style: str) -> dict:
    points = []
    for x, z in road.points:
        rounded = [round(x, 2), round(z, 2)]
        if not points or rounded != points[-1]:
            points.append(rounded)
    return {
        "id": road.id,
        "start": points[0],
        "end": points[-1],
        "width": road.width,
        "style": style,
        "waypoints": points,
    }
