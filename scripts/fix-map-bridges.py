#!/usr/bin/env python3
"""Stand every bridge of a map on both of its banks, square to the river.

The engine draws a bridge where the map writes it, and its rivers wander off the
line the map writes for them. So the place of a bridge is worked out from the
water as drawn (``map_bridges.py``). A bridge that already runs from bank to bank
stays as it is; any other is rebuilt at the nearest place where one can stand, and
the roads that led to it are laid to its new ends.

    # what CI runs: every shipped map, no compiler needed, exits 1 on a bad bridge
    python3 scripts/fix-map-bridges.py --check

    # correct the bridges of a map and their roads
    python3 scripts/fix-map-bridges.py assets/maps/map_battle_trebia.json

Run ``fix-map-prop-overlaps.py`` afterwards to move props a road now runs over.
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from collections.abc import Callable
from dataclasses import dataclass, replace
from itertools import groupby
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import canonical_json
from map_bridges import (
    ROAD_REACH,
    Deck,
    Point,
    Water,
    engine,
    nearest_on_line,
    rebuild,
    road_faults,
    standing_faults,
)
from map_road_network import placement
from map_water_geometry import world_frame

MAPS = Path(__file__).resolve().parent.parent / "assets" / "maps"

APPROACH = 5.0
"""A road from the side turns this far out and then runs straight onto the deck."""

SHARPEST_TURN = 50.0

LINK = 9.0
"""A road that passes a bridge within this reach gets a piece of road to it."""

Line = list[Point]


@dataclass(frozen=True)
class Road:
    """A road of the map in world metres, and its entry in the file."""

    entry: dict
    line: Line


@dataclass(frozen=True)
class Bridgehead:
    end: Point
    outward: Point

    @property
    def turn(self) -> Point:
        return (
            self.end[0] + self.outward[0] * APPROACH,
            self.end[1] + self.outward[1] * APPROACH,
        )

    def way_from(self, point: Point, roads: list[Road]) -> Line:
        """What a road needs to run from a point straight onto the deck. The last
        metres are laid once, and later roads end where they begin."""
        dx, dz = point[0] - self.end[0], point[1] - self.end[1]
        ahead = dx * self.outward[0] + dz * self.outward[1]
        if ahead >= math.hypot(dx, dz) * math.cos(math.radians(SHARPEST_TURN)):
            return [self.end]
        if any(self.turn in road.line for road in roads):
            return [self.turn]
        return [self.turn, self.end]


@dataclass(frozen=True)
class Move:
    """A bridge that was rebuilt."""

    old: Deck
    new: Deck

    @property
    def heads(self) -> tuple[Bridgehead, Bridgehead]:
        ux, uz = self.new.axis
        return Bridgehead(self.new.start, (-ux, -uz)), Bridgehead(
            self.new.end, (ux, uz)
        )

    def head_near(self, point: Point) -> Bridgehead:
        return self.heads[self.new.locate(point)[0] > self.new.length * 0.5]

    def touches(self, point: Point) -> bool:
        return self.old.holds(point, 0.5) or self.new.holds(point, APPROACH)

    def relay(self, line: Line, laid: list[Road]) -> Line:
        """A road led to the new deck wherever it touches the old one or the new."""
        runs = [(on, list(points)) for on, points in groupby(line, self.touches)]
        led: Line = []
        for index, (on_bridge, points) in enumerate(runs):
            if not on_bridge:
                led += points
                continue
            before = [run[-1] for _, run in runs[:index][-1:]]
            after = [run[0] for _, run in runs[index + 1 :][:1]]
            heads = {self.head_near(point) for point in before + after}
            if before and after and len(heads) == 1:
                led.append(heads.pop().turn)
                continue
            for point in before:
                led += self.head_near(point).way_from(point, laid)
            for point in after:
                led += reversed(self.head_near(point).way_from(point, laid))
        return [point for point, _ in groupby(led)]


def link(head: Bridgehead, roads: list[Road]) -> list[Road]:
    """The piece of road a deck still needs to the road that passes it by."""
    passing = [(nearest_on_line(head.end, road.line), road) for road in roads]
    if not passing:
        return []
    point, road = min(passing, key=lambda pair: math.dist(pair[0], head.end))
    if not ROAD_REACH < math.dist(point, head.end) <= LINK:
        return []
    kept = {key: road.entry[key] for key in ("style", "width") if key in road.entry}
    way = [point, *head.way_from(point, [])]
    return [Road(kept, [point for point, _ in groupby(way)])]


class Crossings:
    """The water, bridges and roads of a map in world metres."""

    def __init__(self, map_data: dict):
        self.map_data = map_data
        self.to_world, self.to_map = world_frame(map_data)
        self.water = Water.of(map_data)
        narrowest = engine("k_min_bridge_width")
        self.decks = [
            Deck(
                tuple(self.to_world(bridge["start"])),
                tuple(self.to_world(bridge["end"])),
                max(narrowest, float(bridge.get("width", narrowest))),
            )
            for bridge in map_data.get("bridges") or []
        ]
        self.roads = [
            Road(road, [tuple(self.to_world(p)) for p in placement.road_points(road)])
            for road in map_data.get("roads") or []
        ]

    def standing_faults(self, index: int) -> list[str]:
        deck = self.decks[index]
        return standing_faults(deck, self.water) + [
            f"it stands on bridge {other}"
            for other in range(index)
            if deck.meets(self.decks[other])
        ]

    def road_faults(self, index: int) -> list[str]:
        return road_faults(self.decks[index], [road.line for road in self.roads])

    def room_for(self, index: int, name: str) -> Callable[[Deck], bool]:
        """Whether a deck stands clear of the buildings and the other bridges."""
        built = [
            item
            for item in placement.collect(self.map_data, name)
            if item.kind == "structure"
        ]
        others = self.decks[:index] + self.decks[index + 1 :]

        def has_room(deck: Deck) -> bool:
            corridor = placement.Segment(
                *self.to_map(deck.start), *self.to_map(deck.end), deck.width * 0.5
            )
            return not any(deck.meets(other) for other in others) and all(
                corridor.depth_into(item, 0.0) <= 0.0 for item in built
            )

        return has_room

    def move(self, index: int, new: Deck) -> None:
        moved = Move(self.decks[index], new)
        self.decks[index] = new
        laid: list[Road] = []
        for road in self.roads:
            line = moved.relay(road.line, laid)
            if len(line) > 1:
                laid.append(replace(road, line=line))
        for head in moved.heads:
            laid += link(head, laid)
        self.roads = laid

    def write(self) -> None:
        """Put bridges and roads back into the map; a point that stayed keeps its
        digits."""
        bridges = self.map_data["bridges"]
        points = [bridge[end] for bridge in bridges for end in ("start", "end")]
        for road in self.map_data.get("roads") or []:
            points += [road["start"], *(road.get("waypoints") or []), road["end"]]
        written = {tuple(self.to_world(point)): point for point in points}

        def as_written(point: Point) -> list[float]:
            return written.get(point) or [
                placement.tidy(value) for value in self.to_map(point)
            ]

        def entry(road: Road) -> dict:
            points = [as_written(point) for point in road.line]
            ends = {"start": points[0], "end": points[-1]}
            detour = len(points) > 2 or "waypoints" in road.entry
            return road.entry | ends | ({"waypoints": points} if detour else {})

        for bridge, deck in zip(bridges, self.decks, strict=True):
            bridge["start"], bridge["end"] = as_written(deck.start), as_written(
                deck.end
            )
        self.map_data["roads"] = [entry(road) for road in self.roads]


def repair(map_data: dict, name: str) -> list[str]:
    """Rebuild every bridge at fault, and say for each what was done."""
    crossings = Crossings(map_data)
    done = []
    for index, old in enumerate(crossings.decks):
        standing = crossings.standing_faults(index)
        found = standing + crossings.road_faults(index)
        if not found:
            continue
        new = old
        if standing:
            new = rebuild(old, crossings.water, crossings.room_for(index, name))
        if new is None:
            done.append(f"bridge {index}: no place near it to stand")
            continue
        crossings.move(index, new)
        distance = math.dist(old.at(old.length * 0.5), new.at(new.length * 0.5))
        done.append(
            f"bridge {index}: {old.length:.1f} m -> {new.length:.1f} m, "
            f"moved {distance:.1f} m ({'; '.join(found)})"
        )
    if done:
        crossings.write()
    return done


def main() -> int:
    parser = argparse.ArgumentParser(description=(__doc__ or "").split("\n")[0])
    parser.add_argument("maps", nargs="*", type=Path, help="Maps (default: all).")
    parser.add_argument("--check", action="store_true", help="Only report faults.")
    args = parser.parse_args()

    bridges = wrong = 0
    for path in args.maps or sorted(MAPS.glob("map_*.json")):
        map_data = json.loads(path.read_text(encoding="utf-8"))
        if not args.check and (done := repair(map_data, path.name)):
            path.write_text(canonical_json.dumps(map_data), encoding="utf-8")
            print(f"{path.name}:", *done, sep="\n  ")
        crossings = Crossings(map_data)
        for index in range(len(crossings.decks)):
            if found := crossings.standing_faults(index) + crossings.road_faults(index):
                wrong += 1
                x, z = map_data["bridges"][index]["start"][:2]
                print(f"{path.name}: bridge {index} at ({x}, {z}): {'; '.join(found)}")
        bridges += len(crossings.decks)
    print(f"{bridges} bridges, {wrong} at fault")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
