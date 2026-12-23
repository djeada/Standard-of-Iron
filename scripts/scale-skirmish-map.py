#!/usr/bin/env python3
"""Blow a grid-coordinate skirmish map up without changing its layout.

    scripts/scale-skirmish-map.py <map.json> --factor 1.35 [--out <file>]

The whole map is one uniform enlargement about its centre: every position --
bases, structures, props, hills, lakes, forests, rivers, roads, ruins, zones,
spawns -- moves to ``centre + (p - centre) * factor``, and every area grows by
the same factor (hills and clearings, lakes, forests, undead zones, wildlife
ranges). So the new map is the old one at a bigger scale: what was in a corner
is still in that corner, at the same fraction of the map, in the same order.
Heights stay as authored: a hill as tall as before over a wider base is no
steeper, so nothing walkable becomes a wall; taller relief made entrance ramps
step and changed nothing for the better.

What has a physical size keeps it: buildings, props, units, river and road
widths, bridges (each stays centred on its river, which keeps its width),
dressing (each kind has a fixed footprint), fire light radii, and the levelled
"fields" floor round each barracks, which is sized for farm plots.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path


class Spreader:
    def __init__(self, data: dict, factor: float):
        grid = data["grid"]
        self.factor = factor
        self.old_centre = ((grid["width"] - 1) / 2.0, (grid["height"] - 1) / 2.0)
        self.new_width = int(round(grid["width"] * factor))
        self.new_height = int(round(grid["height"] * factor))
        self.new_centre = ((self.new_width - 1) / 2.0, (self.new_height - 1) / 2.0)

    def scaled(self, x: float, z: float) -> tuple[float, float]:
        ox, oz = self.old_centre
        nx, nz = self.new_centre
        return (nx + (x - ox) * self.factor, nz + (z - oz) * self.factor)


def r(value: float) -> float:
    return round(value, 2)


def move_xz(item: dict, spread: Spreader) -> None:
    x, z = spread.scaled(float(item["x"]), float(item["z"]))
    item["x"], item["z"] = r(x), r(z)


def move_point(point: list, spread: Spreader) -> list:
    x, z = spread.scaled(float(point[0]), float(point[1]))
    return [r(x), r(z)] + list(point[2:])


def grow(item: dict, keys: tuple[str, ...], factor: float) -> None:
    for key in keys:
        if key in item and isinstance(item[key], (int, float)):
            item[key] = r(item[key] * factor)


def spread_map(data: dict, factor: float) -> dict:
    if data.get("coord_system", "grid") != "grid":
        raise SystemExit("only grid-coordinate maps are supported")
    spread = Spreader(data, factor)

    for key in ("structures", "spawns", "world_props", "firecamps", "landmarks"):
        for item in data.get(key, []):
            move_xz(item, spread)

    for item in data.get("terrain", []):
        move_xz(item, spread)
        # A "fields" floor is levelled to fit farm plots, which keep their
        # size; growing it only cuts notches into the hills beside the camp.
        if not item.get("fields"):
            grow(item, ("width", "depth", "thickness"), factor)
        for entrance in item.get("entrances", []):
            move_xz(entrance, spread)

    for item in data.get("lakes", []):
        move_xz(item, spread)
        grow(item, ("width", "depth"), factor)

    for item in data.get("forests", []):
        move_xz(item, spread)
        grow(item, ("radius",), factor)

    for item in data.get("undead_zones", []):
        move_xz(item, spread)
        grow(item, ("radius", "leash_radius"), factor)

    for item in data.get("dressing", []):
        if "x" in item and "z" in item:
            move_xz(item, spread)
        for key in ("from", "to"):
            if key in item:
                item[key] = move_point(item[key], spread)

    for item in data.get("fords", []):
        item["position"] = move_point(item["position"], spread)

    for river in data.get("rivers", []):
        for key in ("start", "end"):
            if key in river:
                river[key] = move_point(river[key], spread)
        if "waypoints" in river:
            river["waypoints"] = [move_point(p, spread) for p in river["waypoints"]]

    # A bridge spans a river whose width does not change: it keeps its
    # length and heading and only its middle moves.
    bridge_ends: dict[tuple[float, float], list] = {}
    for bridge in data.get("bridges", []):
        (sx, sz), (ex, ez) = bridge["start"][:2], bridge["end"][:2]
        mx, mz = spread.scaled((sx + ex) / 2.0, (sz + ez) / 2.0)
        hx, hz = (ex - sx) / 2.0, (ez - sz) / 2.0
        new_start = [r(mx - hx), r(mz - hz)] + list(bridge["start"][2:])
        new_end = [r(mx + hx), r(mz + hz)] + list(bridge["end"][2:])
        bridge_ends[(round(sx, 2), round(sz, 2))] = new_start
        bridge_ends[(round(ex, 2), round(ez, 2))] = new_end
        bridge["start"], bridge["end"] = new_start, new_end

    def road_point(point: list) -> list:
        key = (round(float(point[0]), 2), round(float(point[1]), 2))
        if key in bridge_ends:
            return list(bridge_ends[key][:2]) + list(point[2:])
        return move_point(point, spread)

    for road in data.get("roads", []):
        for key in ("start", "end"):
            if key in road:
                road[key] = road_point(road[key])
        if "waypoints" in road:
            road["waypoints"] = [road_point(p) for p in road["waypoints"]]

    wildlife = data.get("wildlife", {})
    for kind in ("sheep", "wolves", "monkeys"):
        for area in wildlife.get(kind, {}).get("spawn_areas", []):
            move_xz(area, spread)
            grow(area, ("radius",), factor)

    camera = data.get("camera")
    if camera:
        cx, cz = spread.scaled(camera["center"][0], camera["center"][2])
        camera["center"] = [r(cx), camera["center"][1], r(cz)]
        grow(camera, ("distance", "far"), factor)

    data["grid"]["width"] = spread.new_width
    data["grid"]["height"] = spread.new_height
    return data


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("map", type=Path)
    parser.add_argument("--factor", type=float, required=True)
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    data = json.loads(args.map.read_text())
    spread_map(data, args.factor)
    out = args.out or args.map
    out.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n")


if __name__ == "__main__":
    main()
