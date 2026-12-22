#!/usr/bin/env python3
"""Lay the worked countryside round the two city maps.

Rome and Carthage stand in farmed land: the ager outside Rome's walls, the
chora on Carthage's mainland side and the market gardens of Megara. This writes
those tracts into the map files as ``farmland`` rectangles (world metres, the
renderer cuts them into strips and crops) and gives both maps a fair-weather
sky. It also keeps Rome's Tiber crossings sane (see ``tidy_rome_crossings``)
and its east gate passable (``post_gate_guards``).
Running it again changes nothing.

    scripts/author-city-countryside.py [--check]
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

import canonical_json

REPO = Path(__file__).resolve().parents[1]

# id, centre x, centre z, width, depth, rotation in degrees
FARMLAND = {
    "map_rome.json": [
        ("ager_east_north", 305, -185, 180, 230, 0),
        ("ager_east_south", 305, 150, 180, 170, 0),
        ("ager_north_west", -270, -320, 240, 150, 0),
        ("ager_west", -345, -170, 100, 110, 0),
        ("ager_south_west", -330, 230, 130, 200, 0),
        ("ager_north_east", 150, -350, 90, 80, 0),
    ],
    "map_carthage.json": [
        ("chora_west", -348, 30, 96, 420, 0),
        ("megara_west", -150, -250, 120, 110, 0),
        ("megara_mid", 20, -330, 110, 110, 0),
        ("megara_east", 130, -200, 110, 100, 0),
    ],
}
CLOUD_COVER = 0.32


BRIDGE_DECK = 10.0


def same_point(a, b) -> bool:
    return abs(a[0] - b[0]) < 0.05 and abs(a[1] - b[1]) < 0.05


def tidy_rome_crossings(data: dict) -> None:
    """One bridge per crossing, as wide as a road needs.

    The game stretches a bridge to the drawn banks of the river it crosses, so
    two bridges need real ground between their rivers. The side channel that
    made a Tiber island ran 25 m from the main stream, less than the two drawn
    half-widths: its little bridge butted straight into the big one. The
    channel goes; the road runs on to a single bridge. The main bridges were
    also decked as wide as the river (24 m slabs under a 4.6 m road).
    """
    channel_start, channel_bridge = [-158, -4], [-121.07, 33.2]
    island_joins = ([-139.04, 30.43], [-139.07, 32.79])
    approach = [[-113.07, 33.2], [-124.0, 32.2], [-134.0, 30.9], [-143.04, 30.33]]

    data["rivers"] = [
        river
        for river in data["rivers"]
        if not (same_point(river["start"], channel_start) and river.get("width") == 10)
    ]
    data["bridges"] = [
        bridge
        for bridge in data["bridges"]
        if not same_point(bridge["start"], channel_bridge)
    ]
    for bridge in data["bridges"]:
        if bridge.get("width", 0) > 12:
            bridge["width"] = BRIDGE_DECK
    roads = []
    for road in data["roads"]:
        if any(same_point(road["start"], join) for join in island_joins):
            continue
        if same_point(road["start"], approach[0]) and same_point(
            road["end"], [-125.07, 33.11]
        ):
            road["waypoints"] = approach
            road["end"] = approach[-1]
        roads.append(road)
    data["roads"] = roads


# The Esquiline gate's guard stood in the mouth of the street behind the arch,
# two full troops across the only way in; they flank it now, inside the wall.
GATE_GUARD_POSTS = {
    "porta_esquilina_guard_0": (201.0, -48.5),
    "porta_esquilina_guard_1": (201.5, -31.0),
}


def post_gate_guards(data: dict) -> None:
    for spawn in data["spawns"]:
        post = GATE_GUARD_POSTS.get(spawn.get("id"))
        if post:
            spawn["x"], spawn["z"] = post


def author(name: str) -> str:
    path = REPO / "assets" / "maps" / name
    data = json.loads(path.read_text())
    data["farmland"] = [
        {"id": ident, "x": x, "z": z, "width": width, "depth": depth, "rotation": turn}
        for ident, x, z, width, depth, turn in FARMLAND[name]
    ]
    data.setdefault("environment", {})["cloud_cover"] = CLOUD_COVER
    if name == "map_rome.json":
        tidy_rome_crossings(data)
        post_gate_guards(data)
    return canonical_json.dumps(data)


def main() -> int:
    check = "--check" in sys.argv[1:]
    stale = 0
    for name in FARMLAND:
        path = REPO / "assets" / "maps" / name
        text = author(name)
        if text == path.read_text():
            continue
        stale += 1
        if check:
            print(f"{name}: countryside is out of date")
        else:
            path.write_text(text)
            print(
                f"{name}: wrote {len(FARMLAND[name])} tracts of farmland and the crossings"
            )
    return 1 if check and stale else 0


if __name__ == "__main__":
    raise SystemExit(main())
