#!/usr/bin/env python3
"""Lay a map's roads from its road plan.

A plan in ``scripts/road_plans`` says which places each road joins and why it
is there; the routes themselves are found over the heightfield the engine
builds (``tools/terrain_probe``).  Authored routes are copied by the map's
symmetry so no start gets the better roads.

    # route every plan and report, writing nothing
    python3 scripts/author-map-roads.py

    # rewrite one map's roads
    python3 scripts/author-map-roads.py scripts/road_plans/map_rivers.json --write

Run ``scripts/audit-map-roads.py`` afterwards, and
``scripts/fix-map-prop-overlaps.py`` to move any prop a new road runs over.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from map_road_network import RoadGround, RoutingError, placement, road_json, route_plan
from map_surface_field import ProbeUnavailable, find_probe, load_surface

REPO_ROOT = Path(__file__).resolve().parent.parent
PLAN_DIR = REPO_ROOT / "scripts" / "road_plans"


def author(plan_path: Path, probe: Path, write: bool, verbose: bool) -> bool:
    plan = json.loads(plan_path.read_text(encoding="utf-8"))
    map_path = REPO_ROOT / "assets" / "maps" / plan["map"]
    source = map_path.read_text(encoding="utf-8")
    map_data = json.loads(source)
    style = placement.detect_format(source, map_data)
    if style is None:
        print(f"{map_path.name}: unrecognised formatting", file=sys.stderr)
        return False
    ground = RoadGround(map_data, load_surface(map_path, probe), map_path.name)
    try:
        roads = route_plan(
            ground, plan, (lambda m: print(f"  {m}")) if verbose else lambda m: None
        )
    except RoutingError as error:
        print(f"{map_path.name}: {error}", file=sys.stderr)
        return False
    map_data["roads"] = [
        road_json(road, plan.get("style", "default")) for road in roads
    ]
    print(f"{map_path.name}: {len(plan['routes'])} routes, {len(roads)} roads")
    if write:
        map_path.write_text(placement.render(map_data, style), encoding="utf-8")
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plans", nargs="*", help="Plan files (default: all).")
    parser.add_argument("--write", action="store_true", help="Update the maps.")
    parser.add_argument("--terrain-probe", help="Path to the terrain_probe binary.")
    parser.add_argument("--verbose", action="store_true")
    args = parser.parse_args()
    try:
        probe = find_probe(args.terrain_probe)
    except ProbeUnavailable as error:
        print(error, file=sys.stderr)
        return 1
    plans = [Path(p) for p in args.plans] or sorted(PLAN_DIR.glob("*.json"))
    results = [author(p, probe, args.write, args.verbose) for p in plans]
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
