"""Where a bridge has to stand, worked out from the water the engine draws.

A bridge is right when it carries a road from one bank to the other: both ends on
dry ground over the whole width of the deck, each end along its shore and at the
water's edge, and a road at both. ``standing_faults`` and ``road_faults`` say which
of that is not so, and ``rebuild`` finds the nearest place where a deck stands right.

World metres throughout; ``map_water_geometry.world_frame`` leads there and back.
"""

from __future__ import annotations

import math
import re
from collections.abc import Callable, Iterator
from dataclasses import dataclass
from functools import cached_property, lru_cache
from itertools import pairwise
from pathlib import Path

from map_water_geometry import DrawnReach, Lake, drawn_reaches, map_lakes, world_frame

Point = tuple[float, float]

BRIDGE_HEADER = Path(__file__).resolve().parent.parent / "game/map/bridge_geometry.h"

BANK = 1.0
"""Dry ground the tool leaves between the water and the end of a deck, on top of
the clearance every bank has."""


ROAD_REACH = 1.6
"""`CROSSING_REACH` of the road audit: a road this near a deck's end meets it."""

LINES = 9
STEP = 0.25

LONGEST_SLIDE = 40.0
"""How far along the river a bridge may move to find banks it can stand on."""

SKEW_COST = 1.5
"""Metres a bridge moves to stand one degree squarer to its shores."""

LONGEST_HALF_SPAN = 60.0


@lru_cache(maxsize=None)
def engine(name: str) -> float:
    """A constant of game/map/bridge_geometry.h."""
    source = BRIDGE_HEADER.read_text(encoding="utf-8")
    return float(re.search(rf"\b{name} = ([\d.]+)F;", source).group(1))


def turned(axis: Point, angle: float) -> Point:
    cosine, sine = math.cos(angle), math.sin(angle)
    return axis[0] * cosine - axis[1] * sine, axis[0] * sine + axis[1] * cosine


@dataclass(frozen=True)
class Deck:
    start: Point
    end: Point
    width: float

    @cached_property
    def length(self) -> float:
        return math.dist(self.start, self.end)

    @cached_property
    def axis(self) -> Point:
        return (
            (self.end[0] - self.start[0]) / self.length,
            (self.end[1] - self.start[1]) / self.length,
        )

    @cached_property
    def landing(self) -> float:
        """`bridge_visual_landing_run`: the stone that runs out onto the bank."""
        return min(1.3, max(0.7, self.width * 0.14))

    @property
    def lines(self) -> list[float]:
        """Offsets from the axis that cover the deck, flared ends included."""
        half = self.width * 0.5 * engine("k_bridge_deck_flare")
        return [half * (2.0 * line / (LINES - 1) - 1.0) for line in range(LINES)]

    def at(self, along: float, across: float = 0.0) -> Point:
        ux, uz = self.axis
        return (
            self.start[0] + ux * along - uz * across,
            self.start[1] + uz * along + ux * across,
        )

    def locate(self, point: Point) -> tuple[float, float]:
        ux, uz = self.axis
        dx, dz = point[0] - self.start[0], point[1] - self.start[1]
        return dx * ux + dz * uz, dz * ux - dx * uz

    def reversed(self) -> Deck:
        return Deck(self.end, self.start, self.width)

    def holds(self, point: Point, margin: float) -> bool:
        along, across = self.locate(point)
        return (
            -margin <= along <= self.length + margin
            and abs(across) <= self.width * 0.5 + margin
        )

    def meets(self, other: Deck) -> bool:
        """Whether the middle of one of the two lies on the other."""
        return self.holds(other.at(other.length * 0.5), 0.0) or other.holds(
            self.at(self.length * 0.5), 0.0
        )


class Water:
    """The rivers and lakes of a map, or of the part of it round one place."""

    def __init__(self, reaches: list[DrawnReach], lakes: list[Lake]):
        self.reaches = reaches
        self.lakes = lakes

    @classmethod
    def of(cls, map_data: dict) -> Water:
        to_world, _ = world_frame(map_data)
        lakes = []
        for lake in map_lakes(map_data):
            lake.x, lake.z = to_world([lake.x, lake.z])
            lakes.append(lake)
        return cls(drawn_reaches(map_data), lakes)

    def near(self, centre: Point, radius: float) -> Water:
        def close(reach: DrawnReach) -> bool:
            along, _ = reach.locate(*centre)
            along = min(reach.length, max(0.0, along))
            on_line = (
                reach.start[0] + reach.axis[0] * along,
                reach.start[1] + reach.axis[1] * along,
            )
            return math.dist(centre, on_line) <= radius + reach.width

        return Water(
            [reach for reach in self.reaches if close(reach)],
            [
                lake
                for lake in self.lakes
                if math.dist(centre, (lake.x, lake.z)) <= radius + lake.reach
            ],
        )

    def covers(self, point: Point) -> bool:
        return any(reach.covers(*point) for reach in self.reaches) or any(
            lake.contains(*point) for lake in self.lakes
        )


@dataclass(frozen=True)
class Shore:
    """The edge of the water along one end of a deck.

    ``gaps`` is the dry ground behind that end on each line across the deck, less
    than zero where the end hangs over water, and ``None`` where no water is crossed.
    """

    gaps: tuple[float | None, ...]
    skew: float
    """Degrees between the shore and the end of the deck."""

    @property
    def crossed(self) -> bool:
        return None not in self.gaps

    @property
    def nearest(self) -> float:
        return min(self.gaps)


def slope(offsets: list[float], values: list[float]) -> float:
    """The straight line through values on lines that lie evenly about the axis."""
    return sum(o * v for o, v in zip(offsets, values, strict=True)) / sum(
        o * o for o in offsets
    )


def shore_at_end(deck: Deck, water: Water) -> Shore:
    """The shore under the end of a deck, seen from the bank."""

    def gap(across: float) -> float | None:
        along = deck.length + deck.landing
        while not water.covers(deck.at(along, across)):
            along -= STEP
            if along < 0.0:
                return None
        return deck.length - along

    gaps = tuple(gap(across) for across in deck.lines)
    skew = 0.0 if None in gaps else math.degrees(math.atan(slope(deck.lines, gaps)))
    return Shore(gaps, skew)


def shores(deck: Deck, water: Water) -> tuple[Shore, Shore]:
    """At the start and at the end."""
    near = water.near(deck.at(deck.length * 0.5), deck.length * 0.5 + deck.width)
    return shore_at_end(deck.reversed(), near), shore_at_end(deck, near)


def standing_faults(deck: Deck, water: Water) -> list[str]:
    """What is wrong with the way a deck stands on its two banks, in words."""
    found = []
    clearance = engine("k_water_bank_clearance")
    for name, shore in zip(("start", "end"), shores(deck, water), strict=True):
        if not shore.crossed:
            return ["does not cross the water over its whole width"]
        if shore.nearest < clearance:
            wet = sum(gap < clearance for gap in shore.gaps) / len(shore.gaps)
            found.append(f"{wet:.0%} of its {name} is in the water")
        elif shore.nearest > deck.width * 0.5:
            found.append(f"its {name} lies {shore.nearest:.1f} m inland")
        if abs(shore.skew) > engine("k_bridge_widest_skew_degrees"):
            turn = abs(shore.skew)
            found.append(f"its {name} is turned {turn:.0f} degrees off the shore")
    return found


def road_faults(deck: Deck, roads: list[list[Point]]) -> list[str]:
    """Which ends of a deck no road reaches, on a map that has roads."""
    return [
        f"no road reaches its {name}"
        for name, end in (("start", deck.start), ("end", deck.end))
        if roads and road_gap(end, roads) > ROAD_REACH
    ]


def nearest_on_line(point: Point, line: list[Point]) -> Point:
    """The nearest place to a point on a road."""

    def on_segment(a: Point, b: Point) -> Point:
        dx, dz = b[0] - a[0], b[1] - a[1]
        run = dx * dx + dz * dz
        t = ((point[0] - a[0]) * dx + (point[1] - a[1]) * dz) / run if run else 0.0
        t = min(1.0, max(0.0, t))
        return a[0] + dx * t, a[1] + dz * t

    return min(
        (on_segment(a, b) for a, b in pairwise(line)),
        key=lambda place: math.dist(point, place),
    )


def road_gap(point: Point, roads: list[list[Point]]) -> float:
    """From a point to the middle of the nearest road."""
    return min(math.dist(point, nearest_on_line(point, line)) for line in roads)


def water_line(
    centre: Point, axis: Point, across: float, width: float, water: Water
) -> tuple[float, float] | None:
    """Where the water a deck crosses begins and ends on one line across it.

    Two streams with too little ground between them to set a deck down on count as
    one water.
    """
    line = Deck(centre, (centre[0] + axis[0], centre[1] + axis[1]), width)
    footing = engine("k_water_bank_clearance") + BANK + line.landing

    def edge(direction: float) -> float | None:
        wet, along = None, 0.0
        while abs(along) - abs(wet or 0.0) <= footing:
            if water.covers(line.at(along, across)):
                wet = along
            along += direction * STEP
            if abs(along) > LONGEST_HALF_SPAN:
                return None
        return wet

    first, last = edge(-1.0), edge(1.0)
    if first is None and last is None:
        return None
    return (last if first is None else first), (first if last is None else last)


def span(centre: Point, axis: Point, width: float, water: Water) -> Deck | None:
    """The deck across the water at one place, square to its two shores."""
    offsets = Deck(centre, (centre[0] + axis[0], centre[1] + axis[1]), width).lines
    lines: list[tuple[float, float]] = []
    for _ in range(4):
        found = [water_line(centre, axis, across, width, water) for across in offsets]
        if None in found:
            return None
        lines = found
        lean = sum(
            math.atan(slope(offsets, shore)) for shore in zip(*lines, strict=True)
        )
        axis = turned(axis, -lean * 0.5)
    footing = engine("k_water_bank_clearance") + BANK
    first = min(line[0] for line in lines) - footing
    last = max(line[1] for line in lines) + footing
    spare = max(0.0, width + 0.1 - (last - first)) * 0.5
    first, last = first - spare, last + spare
    return Deck(
        (centre[0] + axis[0] * first, centre[1] + axis[1] * first),
        (centre[0] + axis[0] * last, centre[1] + axis[1] * last),
        width,
    )


def places_along(
    deck: Deck, reaches: list[DrawnReach]
) -> Iterator[tuple[float, Point, Point]]:
    """Middles of the water up and down stream of a bridge, the nearest first: how far
    away each is, where, and which way a deck crosses there."""
    middle = deck.at(deck.length * 0.5)

    def off(reach: DrawnReach) -> float:
        along = min(reach.length, max(0.0, reach.locate(*middle)[0]))
        ux, uz = reach.axis
        return math.dist(
            middle, (reach.start[0] + ux * along, reach.start[1] + uz * along)
        )

    here = min(range(len(reaches)), key=lambda index: off(reaches[index]))
    along = min(reaches[here].length, max(0.0, reaches[here].locate(*middle)[0]))

    def place(distance: float) -> tuple[float, Point, Point] | None:
        index, position = here, along + distance
        while position < 0.0:
            if (
                index == 0
                or math.dist(reaches[index - 1].end, reaches[index].start) > 0.1
            ):
                return None
            index -= 1
            position += reaches[index].length
        while position > reaches[index].length:
            if (
                index + 1 == len(reaches)
                or math.dist(reaches[index].end, reaches[index + 1].start) > 0.1
            ):
                return None
            position -= reaches[index].length
            index += 1
        reach = reaches[index]
        ux, uz = reach.axis
        offset, _ = reach.section(position)
        across = (-uz, ux)
        if across[0] * deck.axis[0] + across[1] * deck.axis[1] < 0.0:
            across = (uz, -ux)
        return (
            abs(distance),
            (
                reach.start[0] + ux * position - uz * offset,
                reach.start[1] + uz * position + ux * offset,
            ),
            across,
        )

    for step in range(int(LONGEST_SLIDE) + 1):
        for distance in {float(step), -float(step)}:
            if (found := place(distance)) is not None:
                yield found


def rebuild(
    deck: Deck, water: Water, stands_free: Callable[[Deck], bool]
) -> Deck | None:
    """The nearest deck that runs from bank to bank, square to both shores."""
    best, best_cost = None, math.inf
    near = water.near(deck.at(deck.length * 0.5), LONGEST_SLIDE + LONGEST_HALF_SPAN)
    for distance, centre, axis in places_along(deck, water.reaches):
        if distance >= best_cost:
            break
        candidate = span(centre, axis, deck.width, near)
        if (
            candidate is None
            or not stands_free(candidate)
            or standing_faults(candidate, near)
        ):
            continue
        skew = max(abs(shore.skew) for shore in shores(candidate, near))
        cost = distance + skew * SKEW_COST
        if cost < best_cost:
            best, best_cost = candidate, cost
    return best
