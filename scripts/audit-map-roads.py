#!/usr/bin/env python3
"""Check that a skirmish map's roads join places over ground that will carry them.

Measured on the heightfield the engine builds (``tools/terrain_probe``), a road
network must have:

``unwalkable``  no road, edge to edge, over a cell a body cannot stand on.
``steep``       no stretch steeper than the router would lay.
``networks``    exactly one connected network, bridges and fords included.
``off net``     every camp, landmark and crossing touching that network.
``dead ends``   no road ending anywhere but a camp, hamlet, sanctuary, farm,
                crossing, wood or the edge of the map.
``bridge gaps`` a road meeting both ends of every bridge deck and ford.
``in road``     no body standing in a road, and no road wading without a
                crossing (both as ``fix-map-prop-overlaps.py`` measures them).

    # the maps that have a road plan; exits 1 on any defect
    python3 scripts/audit-map-roads.py

    # before and after, as a table
    python3 scripts/audit-map-roads.py --before /path/to/old/maps --report
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from itertools import pairwise
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from map_road_network import (
    MAX_GRADE,
    RAMP_GRADE,
    distance,
    distance_to_polyline,
    map_crossings,
    placement,
    road_line,
    samples_along,
)
from map_surface_field import ProbeUnavailable, find_probe, load_surface

REPO_ROOT = Path(__file__).resolve().parent.parent
PLAN_DIR = REPO_ROOT / "scripts" / "road_plans"

CAMP_REACH = 8.0
LANDMARK_REACH = 12.0
CROSSING_REACH = 1.6
DESTINATION_STRUCTURES = ("barracks", "temple", "marketplace", "farm")
DOORSTEP_REACH = 6.0
EDGE_REACH = 4.0

COLUMNS = (
    ("unwalkable", "unwalkable"),
    ("steep", "steep"),
    ("networks", "networks"),
    ("off_network", "off net"),
    ("dead_ends", "dead ends"),
    ("bridge_gaps", "bridge gaps"),
    ("in_road", "in road"),
)


def unwalkable_samples(roads, surface) -> list[tuple[float, float]]:
    bad = []
    for width, line in roads:
        reach = max(width * 0.5 - 0.6, 0.0)
        for a, b in pairwise(line):
            length = distance(a, b)
            if length < 1e-6:
                continue
            nx, nz = -(b[1] - a[1]) / length, (b[0] - a[0]) / length
            for x, z in samples_along([a, b]):
                if not (
                    0.0 <= x <= surface.width - 1 and 0.0 <= z <= surface.height - 1
                ):
                    bad.append((x, z))
                    continue
                for offset in (-reach, 0.0, reach):
                    cx = min(max(int(round(x + nx * offset)), 0), surface.width - 1)
                    cz = min(max(int(round(z + nz * offset)), 0), surface.height - 1)
                    if not surface.walkable[cz * surface.width + cx]:
                        bad.append((x, z))
                        break
    return bad


def steep_stretches(roads, surface, crossings) -> list[tuple[float, float]]:
    bad = []
    for _, line in roads:
        points = []
        for sample in samples_along(line, 1.0):
            if not points or distance(points[-1], sample) >= 0.9:
                points.append(sample)
        for a, b in pairwise(points):
            if any(c.covers(b, 2.0, c.width * 0.5) for c in crossings):
                continue
            rise = abs(surface.height_at(*b) - surface.height_at(*a))
            ramp = surface.is_hill_entrance(*a) or surface.is_hill_entrance(*b)
            if rise / distance(a, b) > (RAMP_GRADE if ramp else MAX_GRADE) + 0.08:
                bad.append(b)
    return bad


def networks(roads, crossings) -> list[list[int]]:
    lines = [(w, line) for w, line in roads] + [
        (c.width, [c.start, c.end]) for c in crossings
    ]
    parent = list(range(len(lines)))

    def find(i: int) -> int:
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    boxes = []
    for width, line in lines:
        xs, zs = [p[0] for p in line], [p[1] for p in line]
        boxes.append(
            (min(xs) - width, min(zs) - width, max(xs) + width, max(zs) + width)
        )
    for i, (wi, a) in enumerate(lines):
        for j in range(i + 1, len(lines)):
            if find(i) == find(j):
                continue
            box_i, box_j = boxes[i], boxes[j]
            if (
                box_i[2] < box_j[0]
                or box_j[2] < box_i[0]
                or box_i[3] < box_j[1]
                or box_j[3] < box_i[1]
            ):
                continue
            wj, b = lines[j]
            reach = min(wi, wj) * 0.5 + 0.5
            if any(distance_to_polyline(p, b) <= reach for p in samples_along(a)):
                parent[find(i)] = find(j)
    groups: dict[int, list[int]] = {}
    for i in range(len(roads)):
        groups.setdefault(find(i), []).append(i)
    return list(groups.values())


def places_off_network(map_data, roads, crossings) -> list[str]:
    def gap(point) -> float:
        return min(
            (distance_to_polyline(point, line) for _, line in roads), default=1e9
        )

    missing = []
    for structure in map_data.get("structures") or []:
        if structure.get("type") != "barracks" or "x" not in structure:
            continue
        body = placement.building_body("barracks")
        reach = max(body.width, body.depth) * 0.5 + CAMP_REACH
        if gap((structure["x"], structure["z"])) > reach:
            missing.append(str(structure.get("id")))
    for landmark in map_data.get("landmarks") or []:
        if gap((landmark["x"], landmark["z"])) > LANDMARK_REACH:
            missing.append(str(landmark["id"]))
    for crossing in crossings:
        if min(gap(crossing.start), gap(crossing.end)) > CROSSING_REACH:
            missing.append(crossing.id)
    return missing


def is_destination(point, map_data, crossings, surface) -> bool:
    x, z = point
    if (
        min(x, z) <= EDGE_REACH
        or x >= surface.width - 1 - EDGE_REACH
        or z >= surface.height - 1 - EDGE_REACH
    ):
        return True
    for structure in map_data.get("structures") or []:
        if structure.get("type") in DESTINATION_STRUCTURES and "x" in structure:
            body = placement.building_body(structure["type"])
            reach = math.hypot(body.width, body.depth) * 0.5 + DOORSTEP_REACH
            if distance(point, (structure["x"], structure["z"])) <= reach:
                return True
    if any(
        distance(point, (m["x"], m["z"])) <= LANDMARK_REACH
        for m in map_data.get("landmarks") or []
    ):
        return True
    if any(
        distance(point, (f["x"], f["z"])) <= f["radius"] + 1.0
        for f in map_data.get("forests") or []
    ):
        return True
    return any(
        distance(point, end) <= CROSSING_REACH
        for c in crossings
        for end in (c.start, c.end)
    )


def dead_ends(map_data, roads, crossings, surface) -> list[tuple[float, float]]:
    ends = []
    for index, (width, line) in enumerate(roads):
        for point in (line[0], line[-1]):
            joined = any(
                other != index
                and distance_to_polyline(point, b) <= min(width, w) * 0.5 + 0.5
                for other, (w, b) in enumerate(roads)
            )
            if not joined and not is_destination(point, map_data, crossings, surface):
                ends.append(point)
    return ends


def bridge_gaps(roads, crossings) -> list[str]:
    gaps = []
    for crossing in crossings:
        for end in (crossing.start, crossing.end):
            if not any(
                distance_to_polyline(end, line) <= CROSSING_REACH for _, line in roads
            ):
                gaps.append(f"{crossing.id} ({end[0]:.1f}, {end[1]:.1f})")
    return gaps


def bodies_in_road(map_data, name, surface) -> list[str]:
    _, _, violations = placement.audit(
        map_data,
        name,
        0.15,
        placement.ROAD_MARGIN,
        placement.SLOPE_STRADDLE_MARGIN,
        placement.CANOPY_OVERHANG_FRACTION,
        surface,
        placement.GROUND_RELIEF_TOLERANCE,
        placement.RAMP_COVERAGE_TOLERANCE,
    )
    return [v.describe() for v in violations if v.kind in ("road", "crossing")]


def audit(path: Path, probe: Path) -> dict[str, list]:
    map_data = json.loads(path.read_text(encoding="utf-8"))
    surface = load_surface(path, probe, None)
    roads = [
        (float(r.get("width", 3.0)), road_line(r)) for r in map_data.get("roads") or []
    ]
    crossings = list(map_crossings(map_data).values())
    groups = networks(roads, crossings)
    return {
        "unwalkable": unwalkable_samples(roads, surface),
        "steep": steep_stretches(roads, surface, crossings),
        "networks": [map_data["roads"][g[0]].get("id") for g in groups],
        "off_network": places_off_network(map_data, roads, crossings),
        "dead_ends": dead_ends(map_data, roads, crossings, surface),
        "bridge_gaps": bridge_gaps(roads, crossings),
        "in_road": bodies_in_road(map_data, path.name, surface),
    }


def score(findings: dict[str, list]) -> dict[str, int]:
    return {key: len(value) for key, value in findings.items()}


def passes(findings: dict[str, list]) -> bool:
    return all(
        len(value) == (1 if key == "networks" else 0) for key, value in findings.items()
    )


def describe(item) -> str:
    if isinstance(item, tuple):
        return f"({item[0]:.1f}, {item[1]:.1f})"
    return str(item)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("maps", nargs="*", help="Maps (default: those with a plan).")
    parser.add_argument("--before", help="Directory of the maps to compare against.")
    parser.add_argument("--report", action="store_true", help="List every finding.")
    parser.add_argument("--terrain-probe", help="Path to the terrain_probe binary.")
    args = parser.parse_args()
    try:
        probe = find_probe(args.terrain_probe)
    except ProbeUnavailable as error:
        print(error, file=sys.stderr)
        return 1
    paths = [Path(p) for p in args.maps] or [
        REPO_ROOT
        / "assets"
        / "maps"
        / json.loads(plan.read_text(encoding="utf-8"))["map"]
        for plan in sorted(PLAN_DIR.glob("*.json"))
    ]

    headings = ["map", "", *(title for _, title in COLUMNS), "verdict"]
    print("| " + " | ".join(headings) + " |")
    print("|" + "---|" * len(headings))
    failed = False
    reports = []
    for path in paths:
        rows = []
        if args.before:
            old = Path(args.before) / path.name
            if old.exists():
                rows.append(("before", audit(old, probe)))
        findings = audit(path, probe)
        rows.append(("after" if args.before else "now", findings))
        for label, result in rows:
            counts = score(result)
            cells = [path.stem.removeprefix("map_"), label]
            cells += [str(counts[key]) for key, _ in COLUMNS]
            cells.append("pass" if passes(result) else "FAIL")
            print("| " + " | ".join(cells) + " |")
        failed |= not passes(findings)
        reports.append((path.name, findings))

    if args.report:
        for name, findings in reports:
            for key, title in COLUMNS:
                items = findings[key]
                if key == "networks" and len(items) == 1:
                    continue
                for item in items[:12]:
                    print(f"{name}: {title}: {describe(item)}")
                if len(items) > 12:
                    print(f"{name}: {title}: ... {len(items) - 12} more")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
