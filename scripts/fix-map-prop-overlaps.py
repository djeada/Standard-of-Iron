#!/usr/bin/env python3
"""Find and repair authored map objects that sit inside each other or the terrain.

Every object on a map carries the *rectangle* it plants on the ground -- the
same body the engine blocks navigation with, mirrored from
``world_prop_ground_half_extents`` in game/map/map_definition.h and the building
bodies in game/systems/building_collision_registry.cpp.  Rectangles matter: a
ruin is a 5.5 x 4.1 m plinth and a fallen dead tree is 4.2 m of timber one metre
wide, and a disc big enough to hold either of them reserves open ground off the
short flank while leaving the long corners free for something else to stand in.
Keep the tables here in step with the header; the C++ guard
tests/render/prop_model_footprint_test.cpp measures the models and fails if the
header drifts from them.

Nine kinds of defect are reported, and all of them must be at zero:

``overlap``   two solid bodies intersect.
``canopy``    a tree's crown has swallowed something built.  A pine blocks only
              its trunk so that a wood stays walkable, but it *draws* nine
              metres of crown, and a crown centred on a tent is the same
              immersion break as a tent inside a tent even though nothing
              blocks anything.
``road``      a body stands in a road or bridge corridor.  Roads are laid by
              scripts/generate-map-roads.py, which routes around water and slope
              but has never known that props exist, so it paves over statues.
``wall``      a road runs through a wall where there is no gate.
``water``     a body stands in a river or a lake.
``slope``     the ground breaks under the body.  A prop wholly on the flat or
              wholly on the shoulder settles; one lying across a break cannot,
              and the high corner of its model floats.
``crossing``  a road, edge to edge, runs into water with no bridge deck or ford
              under that part of it.
``cliff``     the middle of a road runs over ground nobody can walk.
``ramp``      a body stands in a hill entrance.  The engine cuts a ramp corridor
              from the crown out past the foot of every hill, and it is both the
              only way up and re-graded ground the map JSON never mentions.

``slope``, ``cliff`` and ``ramp`` are measured against the heightfield the engine
actually builds, read back from ``tools/terrain_probe``.  They cannot be derived
from the map JSON: a hill is authored as a centre and a radius, but
`Landform::sample_hill` warps that boundary with fbm, roughens it by up to +-34%
of the radius, unions in an off-centre lobe, widens and hash-rotates the footprint
at campaign scale, and then cuts the ramps.  The audit used to model the authored
ellipse instead and reported zero slope defects on maps carrying 300 of them.

A repair moves the *lower priority* object to the nearest spot within its travel
budget where nothing at all is wrong with it, so it can never trade one defect
for another.  A tree with no such spot is tried a little smaller.  What is left
is only deleted on request: ``--drop-unplaceable`` removes loose dressing and
``--drop-crowded-buildings`` fill houses and colonnade bays; read every deletion
it prints before keeping it.

Structures are not all equally fixed.  A wall ring is geometry -- its segments
are *meant* to abut and must never move -- and a settlement is laid out around
its barracks, temple and marketplace, so those are anchors too.  The homes and
towers dropped into the space between them are fill, and a tower standing inside
the barracks hall is a defect that moving the tower fixes.

A road authored to end at a building's centre runs its last metres through the
hall.  The road is trimmed back to the doorway, unless another road joins it
there.

Intentional contacts are geometry rules, not allowances: abutting wall pieces
and curved terraces, a road arriving at a door, furniture and paving of a road
tagged ``plaza``, an ornamental pool in that paving, a dock's apron over its
quay, and a curtain wall carried over a brook with both ends dry.

``--report`` lists every finding and ``--json`` writes them for the map editor,
whose Problems panel runs this audit with "Check placement".
"""

from __future__ import annotations

import argparse
import json
import math
import re
import sys
from collections import Counter
from collections.abc import Callable
from dataclasses import dataclass, field, replace
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))

import canonical_json
from map_building_bodies import building_body
from map_hill_shapes import hill_half_extents, hill_shape_strokes
from map_surface_field import ProbeUnavailable, SurfaceField, find_probe, load_surface
from map_water_geometry import (
    Lake,
    map_lakes,
    river_points,
    river_water_half_width,
)

WORLD_PROP_RENDER_SCALE = {
    "firecamp": 1.0,
    "tent": 3.0,
    "supply_cart": 1.28,
    "weapon_rack": 0.68,
    "ruins": 2.90,
    "dead_tree": 1.55,
    "boulder": 1.20,
    "pine_tree": 4.50,
    "olive_tree": 4.00,
    "cypress_tree": 3.60,
    "palm_tree": 4.20,
    "plant": 0.55,
    "iron_ore": 1.10,
    "magic_shrine": 1.80,
    "abandoned_home": 1.90,
    "statue": 1.05,
    "graves": 1.55,
    "mausoleum": 2.30,
}

WORLD_PROP_MODEL_HALF_EXTENTS = {
    "ruins": (0.94, 0.70),
    "abandoned_home": (1.16, 0.82),
    "supply_cart": (0.90, 1.42),
    "weapon_rack": (0.88, 0.54),
    "magic_shrine": (0.86, 0.86),
    "statue": (0.55, 0.55),
    "graves": (1.05, 1.08),
    "mausoleum": (1.0, 1.16),
    "tent": (0.69, 0.90),
    "firecamp": (0.90, 0.90),
    "boulder": (0.60, 0.55),
    "iron_ore": (0.82, 0.56),
    "dead_tree": (1.34, 0.35),
    "pine_tree": (1.0, 1.0),
    "olive_tree": (1.0, 1.0),
    "cypress_tree": (1.0, 1.0),
    "palm_tree": (1.0, 1.0),
}
WORLD_PROP_MODEL_HALF_EXTENTS_DEFAULT = (0.55, 0.55)

CANOPY_TYPES = {"pine_tree", "olive_tree", "cypress_tree", "palm_tree"}
"""Trees that block only their trunk.

Grass and stones belong *under* a canopy, and blocking the full crown of a pine
would shave a bald ring 9 m across around every trunk.  ``dead_tree`` is
deliberately not here: it is a log lying on the ground, so all of it is
something you walk around."""

STEM_FRACTION = 0.22
MIN_GROUND_HALF_EXTENT = 0.5

CANOPY_OVERHANG_FRACTION = 0.35
"""How far a crown may lean over a built body, as a share of its own reach.

A tree leaning over the corner of a ruin is scenery and a tree standing in the
middle of a tent is a defect, and the line between them scales with the tree:
a cypress may clip what a pine would swallow whole."""

CANOPY_BLIND_TO = frozenset({"plant"})
"""What a crown is allowed to stand over outright.

Grass belongs under a canopy, and so does another tree -- a wood is crowns
touching by definition -- so canopies are only ever measured against the
built things a crown should not have grown through."""


WALL_TYPES = {"wall_segment", "wall_gate"}

RING_TYPES = {"defense_tower"}
"""Buildings that may be built into a wall run and share its ground."""

ABUTMENT_TOLERANCE = 0.15
"""How far two buildings may run into each other before it is a defect.

Terraces stand wall to wall by design, and a house turned to follow a curving
street touches its neighbour's corner. Buildings therefore owe each other no
clearance, and only a visible interpenetration is reported."""

RING_ABUTMENT = 0.3
"""How far two towers of one ring may share masonry: they are connected."""

QUAY_APRON = 0.9
"""How far a dock may reach past the quay line: it is built on the water's edge."""

LEVEL_GROUND_TOLERANCE = 0.85
FIELD_GROUND_TOLERANCE = 1.6
"""``tolerance_for`` in game/systems/economy/build_site.cpp.

A building is drawn on a stone foundation (render/entity/structure_foundation.cpp)
that closes the gap under its low side, and the game lets a player raise one on
this much relief, so authored buildings are held to the same rule rather than to
the tolerance of a prop that has no foundation."""

ROW_MAX_TURN_DEGREES = 30.0
ROW_SPACING_FRACTION = 0.96
"""Two buildings are a row when they stand side by side, a frontage apart, and
turned no further from each other than a curving street turns them."""

KERB_TOLERANCE = 0.05
"""A building front may stand on the kerb; only paving under it is a defect."""

CANOPY_OPEN_GROUND = frozenset({"farm"})
"""Bodies with no roof for a crown to grow through."""

ARRIVAL_DEPTH = 1.0
ARRIVAL_REACH = 2.0
"""A road that *ends* at a building has arrived at its door, not run into it.

The end must lie no further inside the body than ``ARRIVAL_DEPTH`` and no further
outside it than the road's half width plus ``ARRIVAL_REACH``.  A road that
carries on past the building gets no such allowance."""

PLAZA_FURNITURE = {
    "statue",
    "supply_cart",
    "weapon_rack",
    "palm_tree",
    "cypress_tree",
    "olive_tree",
}
"""What may stand on a road marked ``"plaza": true``: square furniture, and
the trees planted in the square."""

PLAZA_STYLES = {"stalls", "fountain"}
"""The marketplace styles that are square furniture too: a pitch of market
stalls and a public fountain stand in the open of a square, on its paving."""

SPAWN_BODY_RADIUS = 0.5
"""The default ``navigation_clearance`` in game/core/component.h.

Troops muster on a road as often as beside one and are spread by the formation
pass on the first tick, so a spawn is checked against solid bodies and water but
never against roads or hill rims.

A unit standing inside a tent or a tree trunk on the first frame is the same
defect as a tent inside a tent, so authored spawns are checked against the
world -- but never against each other.  Commanders are deliberately authored on
top of the unit they lead (nine pairs sit at distance 0.0), and the formation
pass spreads them on the first tick; separating them here would scatter every
starting army.
"""


PRIORITY_IMMOVABLE = 200
PRIORITY_ANCHOR = 120
PRIORITY_STRUCTURE_FILL = 70
PRIORITY_FIRECAMP = 60

STRUCTURE_PRIORITY = {
    "wall_segment": PRIORITY_IMMOVABLE,
    "wall_gate": PRIORITY_IMMOVABLE,
    "barracks": PRIORITY_ANCHOR,
    "temple": PRIORITY_ANCHOR,
    "marketplace": PRIORITY_ANCHOR,
    "farm": PRIORITY_ANCHOR,
    "home": PRIORITY_STRUCTURE_FILL,
    "defense_tower": PRIORITY_STRUCTURE_FILL,
}
STRUCTURE_PRIORITY_DEFAULT = PRIORITY_ANCHOR
PRIORITY_SPAWN = 1

WALL_LOCK_GAP = 1.0
"""A fill building this close to a wall is read as part of the ring.

A corner tower or a gatehouse is ring geometry even though its type says fill,
and sliding it off the ring opens a hole no wall segment covers.  Measured over
every map in ``assets/maps``, the nearest a free-standing home or tower sits to
a wall body is 0.81 m and all but one clear 2 m, so this locks a gatehouse or a
corner tower without freezing ordinary settlement fill."""

DEFAULT_ROAD_WIDTH = 3.0
DEFAULT_BRIDGE_WIDTH = 8.0
DEFAULT_RIVER_WIDTH = 4.0

PROP_PRIORITY = {
    "abandoned_home": 55,
    "ruins": 50,
    "magic_shrine": 50,
    "statue": 45,
    "mausoleum": 55,
    "graves": 22,
    "firecamp": 40,
    "tent": 30,
    "supply_cart": 28,
    "weapon_rack": 26,
    "iron_ore": 20,
    "boulder": 18,
    "pine_tree": 12,
    "olive_tree": 12,
    "cypress_tree": 12,
    "palm_tree": 12,
    "dead_tree": 10,
    "plant": 5,
}
PROP_PRIORITY_DEFAULT = 25

ROAD_MARGIN = 0.2
"""How far clear of the kerb a body has to stand.

Small on purpose: props are meant to line a road, and demanding a metre of
verge would march every camp back off its own street."""

SLOPE_STRADDLE_MARGIN = 0.35
"""How far a body may hang over the rim of a hill before the ground breaks.

Prop renderers settle a model on the *lowest* ground its footprint spans, so a
body wholly on the flat or wholly on the shoulder sits flush either way.  What
cannot be settled is a body lying across the rim, where the ground under one
half is metres below the other."""

RIM_TOLERANCE_FRACTION = 0.5
"""The share of itself a body may hang over a rim, over and above the margin.

Camps are pitched against banks on purpose and a ruin is often built into a
shoulder, so clipping an edge is not a defect; a body whose *centre* is nearer
the rim than half its own reach is genuinely lying across the break.

Only used when there is no terrain probe to measure the real ground with."""

GROUND_RELIEF_TOLERANCE = 0.35
"""How far the ground may break under one body, in metres.

A model is settled on the lowest ground its footprint spans, so this is also how
far its high corner floats.  Measured over every shipped map, relief is a
continuum up to about a quarter of a metre -- ordinary gentle ground, 599 bodies
above 0.10 m thinning to 357 above 0.25 -- and then flattens into a separate
population that barely moves between 0.30 m and 0.50 m.  Those are the bodies
lying across a real break, and 0.35 sits in the gap between the two."""

RAMP_COVERAGE_TOLERANCE = 0.15
"""The share of a footprint that may stand in a hill entrance.

Not zero: the corridor is wide -- `k_campaign_hill_entry_ramp_cells` alone is
7.25 cells of half width before the mouth flare -- and a tent pitched beside a
ramp with one corner over the edge of it is scenery.  A body with a sixth of
itself on the ramp is in the gateway."""


def prop_ground_half_extents(prop_type: str, scale: float) -> tuple[float, float]:
    render_scale = WORLD_PROP_RENDER_SCALE.get(prop_type, 1.0) * scale
    if prop_type in CANOPY_TYPES:
        model = (STEM_FRACTION, STEM_FRACTION)
    else:
        model = WORLD_PROP_MODEL_HALF_EXTENTS.get(
            prop_type, WORLD_PROP_MODEL_HALF_EXTENTS_DEFAULT
        )
    return (
        max(MIN_GROUND_HALF_EXTENT, model[0] * render_scale),
        max(MIN_GROUND_HALF_EXTENT, model[1] * render_scale),
    )


def prop_canopy_half_extents(prop_type: str, scale: float) -> tuple[float, float]:
    """The crown a tree draws, as opposed to the trunk it blocks.

    ``prop_ground_half_extents`` shrinks a canopy to its stem so that scatter
    and soldiers may pass under it.  Nothing may be *built* under it, so the
    drawn crown is measured separately."""
    render_scale = WORLD_PROP_RENDER_SCALE.get(prop_type, 1.0) * scale
    model = WORLD_PROP_MODEL_HALF_EXTENTS.get(
        prop_type, WORLD_PROP_MODEL_HALF_EXTENTS_DEFAULT
    )
    return (model[0] * render_scale, model[1] * render_scale)


@dataclass
class Placeable:
    """One solid body on the map, as an oriented rectangle or a disc."""

    key: str
    kind: str
    name: str
    x: float
    z: float
    half_x: float
    half_z: float
    priority: int
    payload: dict = field(repr=False, default_factory=dict)

    rotation: float = 0.0
    """Radians, matching the prop shaders.  Buildings are pre-inflated instead."""

    is_disc: bool = False
    body_type: str = ""
    x_field: str = "x"
    z_field: str = "z"
    moved: float = 0.0
    travel_budget: float = 0.0
    avoids_roads: bool = True
    avoids_slope_rims: bool = True

    is_ring: bool = False
    """Part of a defensive ring: a wall run, or a tower locked onto one."""

    canopy_half: tuple[float, float] | None = None
    """The crown this body draws, when it draws one bigger than it blocks."""

    offset_x: float = 0.0
    offset_z: float = 0.0
    """Where the body's centre sits from the authored position."""

    new_scale: float | None = None
    """The smaller scale the repair gave a tree that fitted nowhere."""

    def canopy_body(self) -> "Placeable | None":
        """This tree as the crown it draws, ready to be measured like any body."""
        if self.canopy_half is None:
            return None
        return Placeable(
            key=self.key,
            kind=self.kind,
            name=self.name,
            x=self.x,
            z=self.z,
            half_x=self.canopy_half[0],
            half_z=self.canopy_half[1],
            rotation=self.rotation,
            priority=self.priority,
            body_type=self.body_type,
        )

    @property
    def radius(self) -> float:
        """The disc that contains the whole body, corners included."""
        return math.hypot(self.half_x, self.half_z)

    def ground_footprint(self, surface: SurfaceField) -> list[tuple[float, float]]:
        """The patch of ground this body has to stand on, as sample points.

        A canopy tree is measured across its trunk.  Its crown hangs over
        whatever it likes -- that is what the ``canopy`` check is for -- but only
        the stem is planted, and judging a pine by the nine metres of ground
        under its crown would call every tree on a hillside a defect."""
        half_x, half_z = self.half_x, self.half_z
        if self.canopy_half is not None:
            half_x = half_z = max(half_x, half_z) * STEM_FRACTION
        return surface.footprint_samples(
            self.x, self.z, half_x, half_z, self.rotation, self.is_disc
        )

    def support_radius(self, unit_x: float, unit_z: float) -> float:
        """How far the body reaches from its centre along one bearing.

        A dead tree reaches 2 m along its length and 0.5 m across it; judging
        either against the disc that bounds both would call half the map a
        defect."""
        if self.is_disc:
            return self.half_x
        own_axes = self.axes()
        return self.half_x * abs(
            unit_x * own_axes[0][0] + unit_z * own_axes[0][1]
        ) + self.half_z * abs(unit_x * own_axes[1][0] + unit_z * own_axes[1][1])

    def axes(self) -> tuple[tuple[float, float], tuple[float, float]]:
        cosine = math.cos(self.rotation)
        sine = math.sin(self.rotation)
        return (cosine, sine), (-sine, cosine)

    def contains_depth(self, x: float, z: float, radius: float) -> float:
        """How deep a disc at (x, z) sits inside this body; <= 0 when clear."""
        cosine = math.cos(self.rotation)
        sine = math.sin(self.rotation)
        dx = x - self.x
        dz = z - self.z
        local_x = cosine * dx + sine * dz
        local_z = -sine * dx + cosine * dz
        gap_x = abs(local_x) - self.half_x
        gap_z = abs(local_z) - self.half_z
        if gap_x <= 0.0 and gap_z <= 0.0:
            return radius - max(gap_x, gap_z)
        return radius - math.hypot(max(gap_x, 0.0), max(gap_z, 0.0))

    def separation_from(
        self, other: "Placeable", clearance: float
    ) -> tuple[float, float, float]:
        """How deep ``self`` sits in ``other``, and the shortest way out.

        Depth and direction are derived together so they can never disagree.
        Two rectangles are separated by the axis theorem, which reports the real
        minimum translation even when one body is entirely inside the other --
        the case that used to degenerate, when an archer standing in the middle
        of a barracks hall looked 0.65 m deep though it was 2.75 m from the
        nearest wall, and got pushed out on a bearing taken from its own name.
        """
        if self.is_disc and other.is_disc:
            dx = self.x - other.x
            dz = self.z - other.z
            distance = math.hypot(dx, dz)
            depth = (self.half_x + other.half_x + clearance) - distance
            if distance < 1e-4:
                return depth, 0.0, 0.0
            return depth, dx / distance, dz / distance

        if self.is_disc or other.is_disc:
            box, disc = (other, self) if self.is_disc else (self, other)
            depth = box.contains_depth(disc.x, disc.z, disc.half_x + clearance)
            cosine = math.cos(box.rotation)
            sine = math.sin(box.rotation)
            dx = disc.x - box.x
            dz = disc.z - box.z
            local_x = cosine * dx + sine * dz
            local_z = -sine * dx + cosine * dz
            inside_x = box.half_x - abs(local_x)
            inside_z = box.half_z - abs(local_z)
            if inside_x > 0.0 and inside_z > 0.0:
                if inside_x <= inside_z:
                    exit_local = (1.0 if local_x >= 0.0 else -1.0, 0.0)
                else:
                    exit_local = (0.0, 1.0 if local_z >= 0.0 else -1.0)
            else:
                offset_x = local_x - min(max(local_x, -box.half_x), box.half_x)
                offset_z = local_z - min(max(local_z, -box.half_z), box.half_z)
                length = math.hypot(offset_x, offset_z)
                exit_local = (
                    (offset_x / length, offset_z / length)
                    if length > 1e-4
                    else (0.0, 0.0)
                )
            exit_x = cosine * exit_local[0] - sine * exit_local[1]
            exit_z = sine * exit_local[0] + cosine * exit_local[1]
            if self.is_disc:
                return depth, exit_x, exit_z
            return depth, -exit_x, -exit_z

        return self._rectangle_separation(other, clearance)

    def _rectangle_separation(
        self, other: "Placeable", clearance: float
    ) -> tuple[float, float, float]:
        offset_x = self.x - other.x
        offset_z = self.z - other.z
        own_axes = self.axes()
        other_axes = other.axes()

        best_depth = math.inf
        best_axis = (0.0, 0.0)
        for axis in (*own_axes, *other_axes):
            reach_self = self.half_x * abs(
                axis[0] * own_axes[0][0] + axis[1] * own_axes[0][1]
            ) + self.half_z * abs(axis[0] * own_axes[1][0] + axis[1] * own_axes[1][1])
            reach_other = other.half_x * abs(
                axis[0] * other_axes[0][0] + axis[1] * other_axes[0][1]
            ) + other.half_z * abs(
                axis[0] * other_axes[1][0] + axis[1] * other_axes[1][1]
            )
            distance = offset_x * axis[0] + offset_z * axis[1]
            depth = reach_self + reach_other + clearance - abs(distance)
            if depth < best_depth:
                best_depth = depth
                sign = 1.0 if distance >= 0.0 else -1.0
                best_axis = (axis[0] * sign, axis[1] * sign)
        return best_depth, best_axis[0], best_axis[1]

    def overlap_with(self, other: "Placeable", clearance: float) -> float:
        """How deep the two solid bodies intersect; <= 0 when they are clear."""
        if self.kind == "structure" and other.kind == "structure":
            clearance = -(ABUTMENT_TOLERANCE + self.row_wedge(other))
            if self.is_ring and other.is_ring:
                clearance = -RING_ABUTMENT
        reach = self.radius + other.radius + clearance
        if math.hypot(self.x - other.x, self.z - other.z) > reach:
            return -math.inf
        return self.separation_from(other, clearance)[0]

    def sample_points(
        self, inset: float = 0.0, step: float = 0.7
    ) -> list[tuple[float, float]]:
        """Points over the whole body, edges and corners included."""
        half_x = max(self.half_x - inset, 0.0)
        half_z = max(self.half_z - inset, 0.0)
        steps_x = max(2, math.ceil(2.0 * half_x / step))
        steps_z = max(2, math.ceil(2.0 * half_z / step))
        cosine, sine = math.cos(self.rotation), math.sin(self.rotation)
        points = []
        for index_z in range(steps_z + 1):
            local_z = -half_z + 2.0 * half_z * index_z / steps_z
            for index_x in range(steps_x + 1):
                local_x = -half_x + 2.0 * half_x * index_x / steps_x
                if self.is_disc and math.hypot(local_x, local_z) > half_x + 1e-6:
                    continue
                points.append(
                    (
                        self.x + local_x * cosine - local_z * sine,
                        self.z + local_x * sine + local_z * cosine,
                    )
                )
        return points

    def row_wedge(self, other: "Placeable") -> float:
        """How far the party walls of two houses in a curved row must cross.

        Neighbours a frontage apart along a bend are turned towards or away from
        each other, and on the inside of the bend their back or front corners
        cross by half their depth times the sine of the turn."""
        turn = math.degrees(self.rotation - other.rotation)
        turn = abs((turn + 180.0) % 360.0 - 180.0)
        if turn > ROW_MAX_TURN_DEGREES:
            return 0.0
        cosine, sine = math.cos(self.rotation), math.sin(self.rotation)
        dx, dz = other.x - self.x, other.z - self.z
        along = abs(cosine * dx + sine * dz)
        across = abs(-sine * dx + cosine * dz)
        frontage = self.half_x + other.half_x
        if along < ROW_SPACING_FRACTION * frontage or across > self.half_z:
            return 0.0
        return 0.5 * (self.half_z + other.half_z) * math.sin(math.radians(turn))

    def exempt_from(self, other: "Placeable") -> bool:
        """Pairs that are meant to touch.

        A body derived from another -- a building and its own goods yard -- shares
        ground with its parent by construction, and the key says so: the yard is
        keyed `structures[3].stockpile`. A goods yard is measured against the props,
        firecamps and spawns that would visibly stand in it, and not against other
        buildings: a neighbouring house or a rampart shoulder touching the yard is a
        layout decision a settlement planner already took, while a campfire inside
        the yard is the immersion break this audit exists to catch. Wall panels abut by definition too, and a
        gatehouse or corner tower is built *into* the run rather than beside it -- 214 of those towers, more than
        half of every overlapping pair on the campaign maps, are the ring doing
        its job.  Two towers overlapping each other is still a defect, so the
        exemption is only ever between a wall and something locked onto it.
        A spawn explicitly authored ``on_wall`` stands on the deck rather than
        inside the wall's ground body; ordinary ground troops still collide.
        """
        if self.kind == "spawn" and other.kind == "spawn":
            return True
        if self.key.startswith(f"{other.key}.") or other.key.startswith(f"{self.key}."):
            return True
        yard, neighbour = (
            (self, other) if self.body_type.endswith("_stockpile") else (other, self)
        )
        if yard.body_type.endswith("_stockpile") and neighbour.kind == "structure":
            return True
        if self.body_type in WALL_TYPES and other.body_type in WALL_TYPES:
            return True
        wall, ring = (self, other) if self.body_type in WALL_TYPES else (other, self)
        return wall.body_type in WALL_TYPES and (
            ring.is_ring
            or (ring.kind == "spawn" and ring.payload.get("on_wall") is True)
        )


def make_prop(key: str, kind: str, prop: dict, prop_type: str, default_priority: int):
    """One world prop as the rectangle its model plants on the ground.

    ``rotation`` is copied across raw.  Props store it unconverted and the prop
    shaders read it as radians, so the ``180`` authored on a ruin is 180
    radians, not half a turn; mirror that oddity or the body will not sit where
    the model is drawn.
    """
    scale = float(prop.get("scale", 1.0) or 1.0)
    half_x, half_z = prop_ground_half_extents(prop_type, scale)
    canopy = (
        prop_canopy_half_extents(prop_type, scale)
        if prop_type in CANOPY_TYPES
        else None
    )
    return Placeable(
        key=key,
        kind=kind,
        name=str(prop.get("id") or prop_type),
        x=float(prop.get("x", 0.0)),
        z=float(prop.get("z", 0.0)),
        half_x=half_x,
        half_z=half_z,
        rotation=float(prop.get("rotation", 0.0) or 0.0),
        priority=PROP_PRIORITY.get(prop_type, default_priority),
        payload=prop,
        body_type=prop_type,
        canopy_half=canopy,
    )


STOCKPILE_YARDS = {"barracks": (5.20, 0.0, 1.45, 2.10)}
"""Building types that draw a goods yard beside themselves.

`(offset_x, offset_z, half_x, half_z)` in the building's own space, mirrored from
`k_stockpile_center_x`/`k_stockpile_half_width` in game/systems/resource_stockpile.h,
which render/entity/barracks_stockpile.cpp lays the crib and the wood, stone and
iron bays out from. The yard reaches 6.65 m along the building's x while the
barracks body itself stops at 4.325, so the last 2.3 m of it is ground the audit
could not see: on map_pinewater_cut a firecamp sits inside the timber camp's yard
and nothing reported it.
"""


def stockpile_yard(building: Placeable) -> Placeable | None:
    """The goods yard beside a building, as a body to measure like any other."""
    yard = STOCKPILE_YARDS.get(building.body_type)
    if yard is None:
        return None
    offset_x, offset_z, half_x, half_z = yard
    facing = math.radians(structure_facing(building.payload))
    cos_f, sin_f = math.cos(facing), math.sin(facing)
    return Placeable(
        key=f"{building.key}.stockpile",
        kind="structure",
        name=f"{building.name} stockpile yard",
        x=building.x - building.offset_x + (offset_x * cos_f) + (offset_z * sin_f),
        z=building.z - building.offset_z - (offset_x * sin_f) + (offset_z * cos_f),
        half_x=half_x,
        half_z=half_z,
        rotation=-facing,
        priority=PRIORITY_IMMOVABLE,
        payload={},
        body_type=f"{building.body_type}_stockpile",
        avoids_roads=False,
        avoids_slope_rims=False,
    )


def structure_facing(structure: dict) -> float:
    """A building's yaw in degrees."""
    return float(structure.get("facing", structure.get("rotation", 0.0)) or 0.0)


def collect(map_data: dict, path_name: str) -> list[Placeable]:
    items: list[Placeable] = []

    for index, prop in enumerate(map_data.get("world_props") or []):
        prop_type = str(prop.get("type", ""))
        items.append(
            make_prop(
                f"world_props[{index}]",
                "world_prop",
                prop,
                prop_type,
                PROP_PRIORITY_DEFAULT,
            )
        )

    for index, camp in enumerate(map_data.get("firecamps") or []):
        items.append(
            make_prop(
                f"firecamps[{index}]", "firecamp", camp, "firecamp", PRIORITY_FIRECAMP
            )
        )

    for index, structure in enumerate(map_data.get("structures") or []):
        items.append(make_structure(f"structures[{index}]", structure, path_name))

    for index, spawn in enumerate(map_data.get("spawns") or []):
        items.append(
            Placeable(
                key=f"spawns[{index}]",
                kind="spawn",
                name=str(spawn.get("id") or spawn.get("type") or "spawn"),
                x=float(spawn.get("x", 0.0)),
                z=float(spawn.get("z", 0.0)),
                half_x=SPAWN_BODY_RADIUS,
                half_z=SPAWN_BODY_RADIUS,
                is_disc=True,
                priority=PRIORITY_SPAWN,
                payload=spawn,
                body_type=str(spawn.get("type", "")),
                avoids_roads=False,
                avoids_slope_rims=False,
            )
        )

    items.extend(
        yard for yard in (stockpile_yard(item) for item in list(items)) if yard
    )

    lock_ring_structures(items)
    return items


class MapContentError(ValueError):
    """A map that cannot be checked, rather than a map with a defect in it."""


def make_structure(key: str, structure: dict, path_name: str) -> Placeable:
    """One building, or one wall run held as the rectangle it actually fills.

    A wall segment is *line* geometry -- ``start`` and ``end``, expanded by
    ``read_structures`` in game/map/map_loader_entities.cpp into a run of panels -- and
    reading it as a point body silently parked 212 wall runs at the map origin,
    where they guarded nothing and reported nothing.  There is no safe default
    for a missing position, so a structure with neither shape is an error.

    A ring is laid across whatever ground it has to hold and a gateway is a hole
    in it for a road to run through, so walls are checked against other bodies
    but never against roads or hill rims.

    A building's ``rotation`` is in **degrees**, unlike a prop's: the engine reads
    it as `rotation_y` and works in degrees throughout -- `fmod(rotation_y, 90)`
    in component_gameplay.h, `rotation_y / 90` in wall_plan_service.cpp,
    `* pi / 180` in production_system.cpp. Every non-zero structure rotation in
    `assets/maps` is 90 or a multiple of it, and reading 90 as radians turned a
    quarter turn into 116 degrees and mis-sized the body it measured.
    """
    body_type = str(structure.get("type", ""))
    priority = STRUCTURE_PRIORITY.get(body_type, STRUCTURE_PRIORITY_DEFAULT)
    name = str(structure.get("id") or body_type or "structure")

    start = structure.get("start")
    end = structure.get("end")
    if start and end:
        start_x, start_z = float(start[0]), float(start[1])
        end_x, end_z = float(end[0]), float(end[1])
        run_x = end_x - start_x
        run_z = end_z - start_z
        length = math.hypot(run_x, run_z)
        half_width = float(structure.get("width", 2.0)) * 0.5
        panel = building_body(body_type)
        return Placeable(
            key=key,
            kind="structure",
            name=name,
            x=0.5 * (start_x + end_x),
            z=0.5 * (start_z + end_z),
            half_x=max(0.5 * length, 0.5 * panel.width),
            half_z=max(half_width, 0.5 * panel.depth),
            rotation=math.atan2(run_z, run_x) if length > 1e-6 else 0.0,
            priority=PRIORITY_IMMOVABLE,
            payload=structure,
            body_type=body_type,
            avoids_roads=False,
            avoids_slope_rims=False,
            is_ring=True,
        )

    if "x" not in structure or "z" not in structure:
        raise MapContentError(
            f"{path_name}: {name} ({body_type or 'no type'}) has neither x/z nor "
            "start/end, so it has no position to check"
        )

    style = str(structure.get("style", ""))
    body = building_body(body_type, style)
    # The end bays carry a gallery over the gatehouse. Like the towers in a
    # wall run, their masonry joins the gate on either side of the passage.
    arena = body_type == "marketplace" and style.startswith("colosseum")
    gate_bay = arena and style.endswith(("_left", "_right"))
    facing = math.radians(structure_facing(structure))
    cosine, sine = math.cos(facing), math.sin(facing)
    offset_x = body.offset_x * cosine + body.offset_z * sine
    offset_z = body.offset_z * cosine - body.offset_x * sine
    return Placeable(
        key=key,
        kind="structure",
        name=name,
        x=float(structure["x"]) + offset_x,
        z=float(structure["z"]) + offset_z,
        offset_x=offset_x,
        offset_z=offset_z,
        half_x=body.width * 0.5,
        half_z=body.depth * 0.5,
        rotation=-facing,
        priority=PRIORITY_IMMOVABLE if arena else priority,
        payload=structure,
        body_type=body_type,
        avoids_roads=body_type not in WALL_TYPES,
        avoids_slope_rims=body_type not in WALL_TYPES,
        is_ring=body_type in WALL_TYPES or gate_bay,
    )


def lock_ring_structures(items: list[Placeable]) -> None:
    """Freeze fill buildings that are close enough to a wall to be part of it.

    A corner tower or a gatehouse is ring geometry even though its type says
    fill, and sliding it off the ring opens a hole no wall segment covers.
    """
    walls = [item for item in items if item.body_type in WALL_TYPES]
    if not walls:
        return
    for item in items:
        if item.body_type not in RING_TYPES:
            continue
        if any(item.overlap_with(wall, WALL_LOCK_GAP) > 0.0 for wall in walls):
            item.priority = PRIORITY_IMMOVABLE
            item.is_ring = True

            item.avoids_slope_rims = False
            item.avoids_roads = False


@dataclass
class Segment:
    x1: float
    z1: float
    x2: float
    z2: float
    half_width: float
    flat_start: bool = False
    flat_end: bool = False
    """A road mesh stops square at its two ends; water and joints are rounded."""

    ends: tuple[tuple[float, float], ...] = ()
    """Both ends of the road this segment is part of."""

    def arrives_at(self, item: Placeable) -> bool:
        """Whether this is the last stretch of a road to a building's door."""
        if item.kind != "structure":
            return False
        for x, z in self.ends:
            inside = item.contains_depth(x, z, 0.0)
            if not -(self.half_width + ARRIVAL_REACH) <= inside <= ARRIVAL_DEPTH:
                continue
            if self.distance(x, z) <= item.radius + self.half_width:
                return True
        return False

    def distance(self, x: float, z: float) -> float:
        dx = self.x2 - self.x1
        dz = self.z2 - self.z1
        length_sq = dx * dx + dz * dz
        if length_sq <= 1e-9:
            return math.hypot(x - self.x1, z - self.z1)
        t = ((x - self.x1) * dx + (z - self.z1) * dz) / length_sq
        t = max(0.0, min(1.0, t))
        return math.hypot(x - (self.x1 + dx * t), z - (self.z1 + dz * t))

    def length(self) -> float:
        return math.hypot(self.x2 - self.x1, self.z2 - self.z1)

    def depth_into(self, item: Placeable, margin: float) -> float:
        """How deep this corridor cuts into a body; <= 0 when they are clear.

        The corridor is walked in half-metre steps rather than solved: a road is
        a chain of capsules and a body is a rotated rectangle, and stepping the
        centre line is both exact enough at these tolerances and impossible to
        get subtly wrong."""
        if self.distance(item.x, item.z) > item.radius + self.half_width + margin:
            return -math.inf
        length = self.length()
        if length <= 1e-6:
            return item.contains_depth(self.x1, self.z1, self.half_width + margin)
        if self.flat_start or self.flat_end:
            return self._square_ended_depth(item, margin, length)
        steps = max(2, int(length / 0.5) + 1)
        deepest = -math.inf
        for step in range(steps + 1):
            t = step / steps
            depth = item.contains_depth(
                self.x1 + (self.x2 - self.x1) * t,
                self.z1 + (self.z2 - self.z1) * t,
                self.half_width + margin,
            )
            deepest = max(deepest, depth)
        return deepest

    def _square_ended_depth(
        self, item: Placeable, margin: float, length: float
    ) -> float:
        ribbon = Placeable(
            key="road",
            kind="road",
            name="road",
            x=(self.x1 + self.x2) * 0.5,
            z=(self.z1 + self.z2) * 0.5,
            half_x=length * 0.5,
            half_z=self.half_width + margin,
            rotation=math.atan2(self.z2 - self.z1, self.x2 - self.x1),
            priority=PRIORITY_IMMOVABLE,
        )
        deepest = item.separation_from(ribbon, 0.0)[0]
        for flat, x, z in (
            (self.flat_start, self.x1, self.z1),
            (self.flat_end, self.x2, self.z2),
        ):
            if not flat:
                deepest = max(
                    deepest, item.contains_depth(x, z, self.half_width + margin)
                )
        return deepest


SEGMENT_CELL = 24.0


class SegmentIndex:
    """Corridor segments bucketed by ground, so a body only meets near ones."""

    def __init__(self, segments: list[Segment]):
        self.cells: dict[tuple[int, int], list[int]] = {}
        self.segments = segments
        for index, segment in enumerate(segments):
            reach = segment.half_width + 1.0
            for key in self._keys(
                min(segment.x1, segment.x2) - reach,
                min(segment.z1, segment.z2) - reach,
                max(segment.x1, segment.x2) + reach,
                max(segment.z1, segment.z2) + reach,
            ):
                self.cells.setdefault(key, []).append(index)

    @staticmethod
    def _keys(min_x: float, min_z: float, max_x: float, max_z: float):
        for cell_x in range(int(min_x // SEGMENT_CELL), int(max_x // SEGMENT_CELL) + 1):
            for cell_z in range(
                int(min_z // SEGMENT_CELL), int(max_z // SEGMENT_CELL) + 1
            ):
                yield cell_x, cell_z

    def near(self, x: float, z: float, radius: float) -> list[Segment]:
        found: set[int] = set()
        for key in self._keys(x - radius, z - radius, x + radius, z + radius):
            found.update(self.cells.get(key, ()))
        return [self.segments[index] for index in sorted(found)]


def road_points(road: dict) -> list[list[float]]:
    """Read the start, waypoints and end in the same order as the map loader."""
    points = []
    for point in [road.get("start"), *(road.get("waypoints") or []), road.get("end")]:
        if not isinstance(point, list) or len(point) < 2:
            continue
        position = [float(point[0]), float(point[1])]
        if not points or position != points[-1]:
            points.append(position)
    return points


def polyline_segments(
    entries,
    default_width: float,
    points_for: Callable[[dict], list[list[float]]] = river_points,
    square_ends: bool = False,
) -> list[Segment]:
    segments: list[Segment] = []
    for entry in entries or []:
        points = points_for(entry)
        half_width = float(entry.get("width", default_width)) * 0.5
        for index, (first, second) in enumerate(zip(points, points[1:], strict=False)):
            segments.append(
                Segment(
                    float(first[0]),
                    float(first[1]),
                    float(second[0]),
                    float(second[1]),
                    half_width,
                    flat_start=square_ends and index == 0,
                    flat_end=square_ends and index == len(points) - 2,
                    ends=((tuple(points[0]), tuple(points[-1])) if square_ends else ()),
                )
            )
    return segments


def collect_water(map_data: dict) -> list[Segment]:
    """Rivers and bridges a body must not stand in."""
    segments: list[Segment] = []
    for river in map_data.get("rivers") or []:
        half_width = river_water_half_width(river, DEFAULT_RIVER_WIDTH)
        points = river_points(river)
        segments.extend(
            Segment(first[0], first[1], second[0], second[1], half_width)
            for first, second in zip(points, points[1:], strict=False)
        )
    return segments + polyline_segments(map_data.get("bridges"), DEFAULT_BRIDGE_WIDTH)


def collect_roads(map_data: dict) -> list[Segment]:
    return polyline_segments(
        [road for road in map_data.get("roads") or [] if not road.get("plaza")],
        DEFAULT_ROAD_WIDTH,
        road_points,
        square_ends=True,
    )


def collect_plazas(map_data: dict) -> list[Segment]:
    return polyline_segments(
        [road for road in map_data.get("roads") or [] if road.get("plaza")],
        DEFAULT_ROAD_WIDTH,
        road_points,
        square_ends=True,
    )


def corridors_for(item: Placeable, terrain: "Terrain") -> list[Segment]:
    """The paving near a body that it has to stay off."""
    if item.body_type in PLAZA_FURNITURE or (
        item.body_type == "marketplace" and item.payload.get("style") in PLAZA_STYLES
    ):
        return terrain.near("roads", item)
    return terrain.near("roads", item) + terrain.near("plazas", item)


def lake_depth(item: Placeable, lake: Lake, inset: float = 0.0) -> float:
    """How far a body reaches into a lake; <= 0 when it is dry."""
    if math.hypot(item.x - lake.x, item.z - lake.z) > item.radius + lake.reach:
        return -math.inf
    if not lake.contains(item.x, item.z, item.radius * 1.25 + 0.5):
        return -math.inf
    wet = [point for point in item.sample_points(inset) if lake.contains(*point)]
    if not wet:
        return -math.inf
    low, high = 0.0, min(lake.width, lake.depth) * 0.5
    for _ in range(10):
        middle = (low + high) * 0.5
        if any(lake.contains(x, z, -middle) for x, z in wet):
            low = middle
        else:
            high = middle
    return max(low, 0.01)


CULVERT_STREAM_WIDTH = 4.0


def spans_culvert(item: Placeable, stream: Segment) -> bool:
    """A curtain wall carried over a brook: both of its ends stand on dry banks."""
    if item.body_type != "wall_segment":
        return False
    if stream.half_width * 2.0 > CULVERT_STREAM_WIDTH:
        return False
    cos, sin = math.cos(item.rotation), math.sin(item.rotation)
    if item.half_x >= item.half_z:
        along_x, along_z = cos * item.half_x, sin * item.half_x
    else:
        along_x, along_z = -sin * item.half_z, cos * item.half_z
    return all(
        stream.distance(item.x + sign * along_x, item.z + sign * along_z)
        > stream.half_width
        for sign in (-1.0, 1.0)
    )


def water_depth(item: Placeable, terrain: "Terrain") -> float:
    """How deep a body stands in water; <= 0 when it is dry."""
    inset = QUAY_APRON if item.payload.get("style") == "dock" else 0.0
    body = item
    if inset:
        body = replace(item, half_x=item.half_x - inset, half_z=item.half_z - inset)
    deepest = -math.inf
    for stream in terrain.near("water", body):
        if not spans_culvert(body, stream):
            deepest = max(deepest, stream.depth_into(body, 0.0))
    for lake in terrain.lakes:
        deepest = max(deepest, lake_depth(body, lake))
    return deepest


ROAD_SAMPLE_STEP = 0.5
CLIFF_TOLERANCE = 1.5
"""Metres a road's middle may graze blocked cells; the rest of its width is open."""
BRIDGE_LANDING = 1.5
FORD_BANK = 1.0


def bridged_or_forded(map_data: dict) -> Callable[[float, float], bool]:
    """Whether a point of water has a deck or shallows to cross it by."""
    bridges = polyline_segments(map_data.get("bridges"), DEFAULT_BRIDGE_WIDTH)
    fords = []
    for ford in map_data.get("fords") or []:
        if ford.get("start") and ford.get("end"):
            x = (float(ford["start"][0]) + float(ford["end"][0])) * 0.5
            z = (float(ford["start"][1]) + float(ford["end"][1])) * 0.5
        elif isinstance(ford.get("position"), list):
            x, z = float(ford["position"][0]), float(ford["position"][-1])
        elif isinstance(ford.get("position"), dict):
            x, z = float(ford["position"]["x"]), float(ford["position"]["z"])
        else:
            x, z = float(ford.get("x", 0.0)), float(ford.get("z", 0.0))
        length = float(ford.get("length", ford.get("width", 6.0)))
        fords.append((x, z, length * 0.5 + FORD_BANK))
    for river in map_data.get("rivers") or []:
        if not river.get("ford"):
            continue
        points = river_points(river)
        half_width = river_water_half_width(river, DEFAULT_RIVER_WIDTH)
        bridges.extend(
            Segment(first[0], first[1], second[0], second[1], half_width)
            for first, second in zip(points, points[1:], strict=False)
        )

    def covered(x: float, z: float) -> bool:
        if any(math.hypot(x - fx, z - fz) <= reach for fx, fz, reach in fords):
            return True
        for deck in bridges:
            length = deck.length()
            if length <= 1e-6:
                continue
            unit_x = (deck.x2 - deck.x1) / length
            unit_z = (deck.z2 - deck.z1) / length
            along = (x - deck.x1) * unit_x + (z - deck.z1) * unit_z
            across = abs((z - deck.z1) * unit_x - (x - deck.x1) * unit_z)
            if (
                -BRIDGE_LANDING <= along <= length + BRIDGE_LANDING
                and across <= deck.half_width + 0.25
            ):
                return True
        return False

    return covered


def faulty_stretches(
    road: dict, offsets: list[float], faulty: Callable[[float, float], bool]
) -> list[list[tuple[float, float]]]:
    """The stretches of one road where any line this far off its middle is at fault."""
    points = road_points(road)
    stretches: list[list[tuple[float, float]]] = []
    current: list[tuple[float, float]] = []
    for first, second in zip(points, points[1:], strict=False):
        length = math.hypot(second[0] - first[0], second[1] - first[1])
        if length <= 1e-6:
            continue
        unit_x = (second[0] - first[0]) / length
        unit_z = (second[1] - first[1]) / length
        steps = max(1, math.ceil(length / ROAD_SAMPLE_STEP))
        for step in range(steps + 1):
            along = length * step / steps
            x = first[0] + unit_x * along
            z = first[1] + unit_z * along
            if any(
                faulty(x - unit_z * offset, z + unit_x * offset) for offset in offsets
            ):
                current.append((x, z))
            elif current:
                stretches.append(current)
                current = []
    if current:
        stretches.append(current)
    return stretches


class RoadRule(NamedTuple):
    """Something a road must not do on any of its lines, given off its middle."""

    kind: str
    offsets: list[float]
    broken_at: Callable[[float, float], bool]
    tolerance: float


def road_rules(
    road: dict, terrain: "Terrain", covered: Callable[[float, float], bool]
) -> list[RoadRule]:
    """Edge to edge out of the water, and its middle on ground a man can walk."""
    reach = max(float(road.get("width", DEFAULT_ROAD_WIDTH)) * 0.5 - 0.1, 0.0)
    rivers = terrain.water[: terrain.river_segments]
    lakes = [
        lake for lake in terrain.lakes if not (road.get("plaza") and lake.ornamental)
    ]
    surface = terrain.surface

    def wet(x: float, z: float) -> bool:
        return any(lake.contains(x, z) for lake in lakes) or any(
            stream.distance(x, z) < stream.half_width for stream in rivers
        )

    def unbridged(x: float, z: float) -> bool:
        return wet(x, z) and not covered(x, z)

    def too_steep(x: float, z: float) -> bool:
        return not (surface.can_walk(x, z) or wet(x, z) or covered(x, z))

    crossing = RoadRule(
        "crossing", [-reach, -reach * 0.5, 0.0, reach * 0.5, reach], unbridged, 0.0
    )
    if surface is None:
        return [crossing]
    return [crossing, RoadRule("cliff", [0.0], too_steep, CLIFF_TOLERANCE)]


def road_violation(
    index: int, road: dict, kind: str, stretch: list[tuple[float, float]]
) -> Violation:
    x, z = stretch[len(stretch) // 2]
    length = ROAD_SAMPLE_STEP * len(stretch)
    body = Placeable(
        key=f"roads[{index}]",
        kind="road",
        name=str(road.get("id") or f"road[{index}]"),
        x=x,
        z=z,
        half_x=0.0,
        half_z=0.0,
        priority=PRIORITY_IMMOVABLE,
        body_type="road",
    )
    return Violation(kind, body, length, detail=f"for {length:.1f} m")


def road_violations(map_data: dict, terrain: "Terrain") -> list[Violation]:
    covered = bridged_or_forded(map_data)
    return [
        road_violation(index, road, rule.kind, stretch)
        for index, road in enumerate(map_data.get("roads") or [])
        for rule in road_rules(road, terrain, covered)
        for stretch in faulty_stretches(road, rule.offsets, rule.broken_at)
        if ROAD_SAMPLE_STEP * len(stretch) > rule.tolerance
    ]


def collect_hill_rims(map_data: dict) -> list[Segment]:
    """Every hill body, as the capsules the engine raises ground along.

    ``map_hill_shapes`` is the same module the road, water and settlement
    generators use, so a ridge authored as an arc is read here as the arc it is
    and not as the ellipse that bounds it -- the concave pocket of a boomerang
    is open ground a camp may stand in.  A blob has no spine at all, so its
    ellipse is walked as a closed ring of hairline capsules that stand in for
    its own boundary."""
    rims: list[Segment] = []
    for feature in map_data.get("terrain") or []:
        if str(feature.get("type", "")).lower() not in ("hill", "mountain"):
            continue
        strokes, half_thickness = hill_shape_strokes(feature)
        if strokes:
            for (start_x, start_z), (end_x, end_z) in strokes:
                rims.append(Segment(start_x, start_z, end_x, end_z, half_thickness))
            continue
        half_x, half_z = hill_half_extents(feature)
        if half_x <= 0.0 or half_z <= 0.0:
            continue

        center_x = float(feature.get("x", 0.0))
        center_z = float(feature.get("z", 0.0))
        steps = 24
        ring = [
            (
                center_x + half_x * math.cos(2.0 * math.pi * step / steps),
                center_z + half_z * math.sin(2.0 * math.pi * step / steps),
            )
            for step in range(steps + 1)
        ]
        for first, second in zip(ring, ring[1:], strict=False):
            rims.append(Segment(first[0], first[1], second[0], second[1], 0.0))
    return rims


def rim_bearing(item: Placeable, rim: Segment) -> tuple[float, float, float]:
    """Distance from a body's centre to a hill boundary, and the way off it.

    The raised region is everything within ``half_width`` of the spine, so its
    boundary is the offset curve at exactly that distance -- and inside the
    ridge the way off the rim points inward, not outward.
    """
    run_x = rim.x2 - rim.x1
    run_z = rim.z2 - rim.z1
    length_sq = run_x * run_x + run_z * run_z
    if length_sq <= 1e-9:
        near_x, near_z = rim.x1, rim.z1
    else:
        t = ((item.x - rim.x1) * run_x + (item.z - rim.z1) * run_z) / length_sq
        t = max(0.0, min(1.0, t))
        near_x = rim.x1 + run_x * t
        near_z = rim.z1 + run_z * t
    offset_x = item.x - near_x
    offset_z = item.z - near_z
    spine_distance = math.hypot(offset_x, offset_z)
    if spine_distance < 1e-4:
        unit_x, unit_z = 1.0, 0.0
    else:
        unit_x, unit_z = offset_x / spine_distance, offset_z / spine_distance

    signed = spine_distance - rim.half_width
    if signed < 0.0:
        unit_x, unit_z = -unit_x, -unit_z
    return abs(signed), unit_x, unit_z


def straddles_rim(item: Placeable, rims: list[Segment], margin: float) -> float:
    """How far a body hangs over the edge of a hill; <= 0 when it does not.

    Distance from the *boundary*, not from the hill: a prop deep inside a ridge
    and a prop out on the flat both stand on ground that is locally consistent,
    and only the rim breaks under them.  The body is measured along the bearing
    to that rim rather than by the disc that bounds it, and the tolerance grows
    with the body, so clipping the edge of a shoulder with one corner of a
    plinth is not read as the same defect as a tent pitched across it.
    """
    worst = -math.inf
    for rim in rims:
        distance, unit_x, unit_z = rim_bearing(item, rim)
        reach = item.support_radius(unit_x, unit_z)
        tolerance = max(margin, reach * RIM_TOLERANCE_FRACTION)
        worst = max(worst, reach - tolerance - distance)
    return worst


@dataclass
class Violation:
    kind: str
    item: Placeable
    depth: float
    other: Placeable | None = None
    detail: str = ""

    def describe(self) -> str:
        if self.kind == "overlap" and self.other is not None:
            return (
                f"{self.item.name} ({self.item.kind}) x {self.other.name} "
                f"({self.other.kind}) overlap {self.depth:.2f}"
            )
        if self.kind == "canopy" and self.other is not None:
            return (
                f"{self.item.name} ({self.item.kind}) crown over "
                f"{self.other.name} ({self.other.kind}) by {self.depth:.2f}"
            )
        if self.kind in ("slope", "ramp"):
            return (
                f"{self.item.name} ({self.item.kind}) on "
                f"{'broken ground' if self.kind == 'slope' else 'a hill entrance'}"
                f"{', ' + self.detail if self.detail else ''}"
            )
        if self.kind == "wall":
            return f"{self.item.name} ({self.item.kind}) closes a road, no gate there"
        return (
            f"{self.item.name} ({self.item.kind}) in {self.kind}"
            f"{' ' + self.detail if self.detail else ''} by {self.depth:.2f}"
        )


def find_overlaps(
    items: list[Placeable], clearance: float
) -> list[tuple[Placeable, Placeable, float]]:
    """All intersecting pairs, worst first.

    A uniform grid keeps this near-linear: the biggest maps carry a few hundred
    props and a plain double loop is fine, but the bucket keeps the repair loop
    cheap when it runs many passes.
    """
    if not items:
        return []
    cell = max(4.0, 2.0 * max(item.radius for item in items) + clearance)
    buckets: dict[tuple[int, int], list[Placeable]] = {}
    for item in items:
        min_x = int((item.x - item.radius) // cell)
        max_x = int((item.x + item.radius) // cell)
        min_z = int((item.z - item.radius) // cell)
        max_z = int((item.z + item.radius) // cell)
        for bucket_x in range(min_x, max_x + 1):
            for bucket_z in range(min_z, max_z + 1):
                buckets.setdefault((bucket_x, bucket_z), []).append(item)

    seen: set[tuple[str, str]] = set()
    pairs: list[tuple[Placeable, Placeable, float]] = []
    for (bucket_x, bucket_z), bucket in buckets.items():
        neighbours: list[Placeable] = []
        for offset_x in (-1, 0, 1):
            for offset_z in (-1, 0, 1):
                neighbours.extend(
                    buckets.get((bucket_x + offset_x, bucket_z + offset_z), [])
                )
        for item in bucket:
            for other in neighbours:
                if item.key == other.key:
                    continue
                pair_key = tuple(sorted((item.key, other.key)))
                if pair_key in seen:
                    continue
                seen.add(pair_key)
                if item.exempt_from(other):
                    continue
                overlap = item.overlap_with(other, clearance)
                if overlap > 1e-3:
                    pairs.append((item, other, overlap))
    pairs.sort(key=lambda entry: entry[2], reverse=True)
    return pairs


def canopy_intrusion(
    tree: Placeable, other: Placeable, fraction: float
) -> tuple[float, float, float]:
    """How far a crown has grown *through* a body, and the way back out.

    Depth alone would call every tree beside a wall a defect, so what is
    reported is the depth beyond the lean the crown is allowed: a pine may
    overhang a ruin by a third of its own reach along that bearing and still
    read as a tree standing next to a ruin."""
    crown = tree.canopy_body()
    if crown is None or math.hypot(tree.x - other.x, tree.z - other.z) > (
        crown.radius + other.radius
    ):
        return -math.inf, 0.0, 0.0
    depth, unit_x, unit_z = crown.separation_from(other, 0.0)
    allowance = crown.support_radius(unit_x, unit_z) * fraction
    return depth - allowance, unit_x, unit_z


def find_canopy_intrusions(items: list[Placeable], fraction: float) -> list[Violation]:
    """Every crown that has swallowed something built, worst first."""
    trees = [item for item in items if item.canopy_half is not None]
    if not trees:
        return []
    built = [
        item
        for item in items
        if item.kind in ("world_prop", "firecamp", "structure")
        and item.canopy_half is None
        and item.body_type not in CANOPY_BLIND_TO
        and item.body_type not in CANOPY_OPEN_GROUND
    ]

    found: list[Violation] = []
    for tree in trees:
        for other in built:
            if other.key == tree.key or tree.exempt_from(other):
                continue
            depth, _, _ = canopy_intrusion(tree, other, fraction)
            if depth > 1e-3:
                found.append(Violation("canopy", tree, depth, other))
    found.sort(key=lambda entry: entry.depth, reverse=True)
    return found


@dataclass
class Terrain:
    """Everything on a map that is not a body but still occupies ground."""

    width: float = 0.0
    height: float = 0.0
    bounded: bool = False
    min_x: float = 0.0
    min_z: float = 0.0
    roads: list[Segment] = field(default_factory=list)
    plazas: list[Segment] = field(default_factory=list)
    water: list[Segment] = field(default_factory=list)
    river_segments: int = 0
    """How many of ``water`` are river, ahead of the bridge decks."""
    lakes: list[Lake] = field(default_factory=list)
    rims: list[Segment] = field(default_factory=list)
    indexes: dict[str, SegmentIndex] = field(default_factory=dict)

    def near(self, name: str, item: Placeable) -> list[Segment]:
        """The ``roads``, ``plazas`` or ``water`` that could touch a body."""
        index = self.indexes.get(name)
        if index is None:
            index = self.indexes[name] = SegmentIndex(getattr(self, name))
        return index.near(item.x, item.z, item.radius + 1.0)

    surface: SurfaceField | None = None
    """The heightfield the engine builds, when there is a probe to build it.

    Present or absent, this decides how ``slope`` is measured: against the real
    ground, or against the authored ellipses in ``rims`` as a fallback."""

    relief_tolerance: float = GROUND_RELIEF_TOLERANCE
    ramp_coverage: float = RAMP_COVERAGE_TOLERANCE


def read_terrain(map_data: dict, surface: SurfaceField | None = None) -> Terrain:
    grid = map_data.get("grid") or {}
    width = float(grid.get("width", 0) or 0)
    height = float(grid.get("height", 0) or 0)
    world_space = str(map_data.get("coord_system", "grid")).lower() == "world"
    if world_space:
        tile_size = float(grid.get("tile_size", 1.0) or 1.0)
        width *= tile_size
        height *= tile_size
    return Terrain(
        width=width,
        height=height,
        bounded=width > 0.0 and height > 0.0,
        min_x=-width * 0.5 if world_space else 0.0,
        min_z=-height * 0.5 if world_space else 0.0,
        roads=collect_roads(map_data),
        plazas=collect_plazas(map_data),
        water=collect_water(map_data),
        river_segments=sum(
            max(len(river_points(river)) - 1, 0)
            for river in map_data.get("rivers") or []
        ),
        lakes=map_lakes(map_data),
        rims=collect_hill_rims(map_data),
        surface=surface,
    )


def ground_defects(item: Placeable, terrain: Terrain) -> tuple[float, float]:
    """How far the ground breaks under a body, and how much of it is on a ramp.

    Both are measured on the surface the engine builds, so a hill that grew,
    rotated or opened a gateway somewhere the JSON never said is measured where
    it actually landed.  Returns ``(0.0, 0.0)`` for a body that is not judged
    against the ground at all -- a wall run is laid across whatever it has to
    hold, and a spawn is spread by the formation pass on the first tick.  An
    anchor building is exempt for the same reason ``may_step_aside`` refuses to
    push one off a slope: a hall built into a hillside is a decision, and a
    defect the repair is forbidden to fix can never reach the zero this audit
    demands.  Anchors are still judged against roads, water and each other."""
    if terrain.surface is None or not item.avoids_slope_rims:
        return 0.0, 0.0
    if item.priority >= PRIORITY_ANCHOR:
        return 0.0, 0.0
    points = item.ground_footprint(terrain.surface)
    return (
        terrain.surface.relief(points),
        terrain.surface.entrance_coverage(points),
    )


def road_clearance(item: Placeable, road_margin: float) -> tuple[float, float]:
    """The verge a body owes a road, and how much of a breach is tolerated."""
    if item.kind == "structure":
        return 0.0, KERB_TOLERANCE
    return road_margin, 1e-3


def road_through_wall(wall: Placeable, terrain: Terrain) -> float:
    """How deep the middle of a road runs into a closed wall; <= 0 when none does.

    Its edges may brush the wall either side of a gate, and a street may end at
    the wall.
    """
    middles = (
        replace(road, half_width=0.0)
        for road in terrain.near("roads", wall)
        if not road.arrives_at(wall)
    )
    return max((middle.depth_into(wall, 0.0) for middle in middles), default=-math.inf)


def relief_tolerance_for(item: Placeable, terrain: Terrain) -> float:
    if item.kind != "structure":
        return terrain.relief_tolerance
    if item.body_type == "farm":
        return FIELD_GROUND_TOLERANCE
    return LEVEL_GROUND_TOLERANCE


def terrain_violations(
    items: list[Placeable], terrain: Terrain, road_margin: float, rim_margin: float
) -> list[Violation]:
    found: list[Violation] = []
    for item in items:
        if item.avoids_roads:
            deepest = -math.inf
            margin, tolerance = road_clearance(item, road_margin)
            for road in corridors_for(item, terrain):
                if not road.arrives_at(item):
                    deepest = max(deepest, road.depth_into(item, margin))
            if deepest > tolerance:
                found.append(Violation("road", item, deepest))
        elif item.body_type == "wall_segment":
            deepest = road_through_wall(item, terrain)
            if deepest > KERB_TOLERANCE:
                found.append(Violation("wall", item, deepest))
        deepest = water_depth(item, terrain)
        if deepest > 1e-3:
            found.append(Violation("water", item, deepest))
        if terrain.surface is not None:
            relief, on_ramp = ground_defects(item, terrain)
            tolerance = relief_tolerance_for(item, terrain)
            if relief > tolerance:
                found.append(
                    Violation(
                        "slope",
                        item,
                        relief - tolerance,
                        detail=f"relief {relief:.2f} m",
                    )
                )
            if on_ramp > terrain.ramp_coverage:
                found.append(
                    Violation(
                        "ramp",
                        item,
                        on_ramp - terrain.ramp_coverage,
                        detail=f"{on_ramp * 100:.0f}% of footprint",
                    )
                )
        elif item.avoids_slope_rims and terrain.rims:
            straddle = straddles_rim(item, terrain.rims, rim_margin)
            if straddle > 1e-3:
                found.append(Violation("slope", item, straddle))
    found.sort(key=lambda entry: entry.depth, reverse=True)
    return found


def inside_map(terrain: Terrain, x: float, z: float, margin: float) -> bool:
    return not terrain.bounded or (
        terrain.min_x + margin <= x <= terrain.min_x + terrain.width - margin
        and terrain.min_z + margin <= z <= terrain.min_z + terrain.height - margin
    )


POSITION_PRECISION = 2
"""Decimals a repaired position is written with, and checked at."""

SEARCH_BEARINGS = 24
SHRINK_STEPS = (0.85, 0.72)
"""Scales tried for a tree with nowhere to stand at its authored size."""


def search_rings(budget: float) -> list[float]:
    """Distances from the authored spot, nearest first."""
    rings, reach = [], 0.0
    while True:
        reach += 0.25 if reach < 2.0 - 1e-6 else 0.75
        if reach > budget + 1e-6:
            return rings
        rings.append(reach)


DROPPABLE_KINDS = ("world_prop", "firecamp")
"""Kinds a repair may delete rather than place.

Dressing, and only dressing. A structure is a decision, a spawn is a seat in the
match, and a wall is geometry a settlement depends on; a plant that cannot stand
anywhere legal is a plant the generator should not have scattered there.
"""

CAPTURABLE_PROP_TYPES = {"magic_shrine", "cursed_gold_vein"}
"""Props that become capturable buildings at runtime and must be preserved."""

DROP_KEY = re.compile(r"^([A-Za-z_]+)\[(\d+)\]$")

FILL_BUILDING_STYLES = {"portico", "basilica"}


def fill_building(item: Placeable) -> bool:
    """A house or one bay of a colonnade: a settlement has hundreds."""
    if item.kind != "structure" or item.is_ring or DROP_KEY.match(item.key) is None:
        return False
    return item.body_type == "home" or (
        item.body_type == "marketplace"
        and item.payload.get("style") in FILL_BUILDING_STYLES
    )


def droppable(item: Placeable) -> bool:
    """Whether this body is dressing the repair is allowed to delete."""
    return (
        item.kind in DROPPABLE_KINDS
        and item.body_type not in CAPTURABLE_PROP_TYPES
        and DROP_KEY.match(item.key) is not None
    )


def drop_unplaceable(
    map_data: dict,
    items: list[Placeable],
    violations: list[Violation],
    buildings: bool = False,
) -> list[Placeable]:
    """Delete what no move could place: dressing, and optionally fill buildings.

    Of each remaining pair the lower-priority side goes, and a body already
    doomed settles every other finding it was part of.
    """
    doomed: dict[str, Placeable] = {}
    for violation in violations:
        sides = [violation.item]
        if violation.other is not None:
            sides.append(violation.other)
        sides = [side for side in sides if side.key.split(".")[0] not in doomed]
        if len(sides) < (2 if violation.other is not None else 1):
            continue
        candidates = sorted(
            (
                side
                for side in sides
                if droppable(side) or (buildings and fill_building(side))
            ),
            key=lambda side: side.priority,
        )
        if candidates:
            doomed[candidates[0].key] = candidates[0]

    by_array: dict[str, set[int]] = {}
    for key in doomed:
        match = DROP_KEY.match(key)
        if match is not None:
            by_array.setdefault(match.group(1), set()).add(int(match.group(2)))

    for array_name, indices in by_array.items():
        entries = map_data.get(array_name) or []
        map_data[array_name] = [
            entry for index, entry in enumerate(entries) if index not in indices
        ]

    items[:] = [item for item in items if item.key not in doomed]
    return list(doomed.values())


def may_step_aside(mover: Placeable, kinds: set[str]) -> bool:
    """Whether this body is allowed to move to clear these kinds of defect.

    Ring geometry never moves.  An anchor building moves only out of a road or
    water, which keeps it where it was placed along the route it serves.
    """
    if mover.priority >= PRIORITY_IMMOVABLE:
        return False
    if mover.priority >= PRIORITY_ANCHOR:
        return bool(kinds & {"road", "water"})
    return True


def travel_budget_for(item: Placeable, budgets: dict[str, float]) -> float:
    if item.kind == "structure" and item.priority >= PRIORITY_ANCHOR:
        return budgets["anchor"]
    return budgets.get(item.kind, budgets["world_prop"])


class Neighbourhood:
    """Bodies bucketed by ground, kept current as the repair moves them."""

    CELL = 8.0
    SLACK = 1.0

    def __init__(self, items: list[Placeable]):
        self.cells: dict[tuple[int, int], dict[str, Placeable]] = {}
        self.keys: dict[str, list[tuple[int, int]]] = {}
        for item in items:
            self.add(item)

    def _span(self, item: Placeable) -> list[tuple[int, int]]:
        reach = item.radius
        if item.canopy_half is not None:
            reach = max(reach, math.hypot(*item.canopy_half))
        reach += self.SLACK
        return [
            (x, z)
            for x in range(
                int((item.x - reach) // self.CELL),
                int((item.x + reach) // self.CELL) + 1,
            )
            for z in range(
                int((item.z - reach) // self.CELL),
                int((item.z + reach) // self.CELL) + 1,
            )
        ]

    def add(self, item: Placeable) -> None:
        keys = self.keys[item.key] = self._span(item)
        for key in keys:
            self.cells.setdefault(key, {})[item.key] = item

    def remove(self, item: Placeable) -> None:
        for key in self.keys.pop(item.key, []):
            self.cells.get(key, {}).pop(item.key, None)

    def near(self, item: Placeable) -> list[Placeable]:
        found: dict[str, Placeable] = {}
        for key in self._span(item):
            found.update(self.cells.get(key, {}))
        found.pop(item.key, None)
        return list(found.values())


@dataclass
class Rules:
    clearance: float = 0.15
    road_margin: float = ROAD_MARGIN
    rim_margin: float = SLOPE_STRADDLE_MARGIN
    canopy_fraction: float = CANOPY_OVERHANG_FRACTION


def crown_conflict(tree: Placeable, built: Placeable, fraction: float) -> bool:
    if tree.canopy_half is None or built.canopy_half is not None:
        return False
    if built.kind == "spawn" or built.body_type in CANOPY_BLIND_TO:
        return False
    if built.body_type in CANOPY_OPEN_GROUND:
        return False
    return canopy_intrusion(tree, built, fraction)[0] > 1e-3


def defect_kinds(
    item: Placeable,
    hood: Neighbourhood,
    terrain: Terrain,
    rules: Rules,
    ignore_below: int = 0,
    first_only: bool = False,
) -> set[str]:
    """Every kind of defect one body has where it stands.

    ``ignore_below`` leaves out neighbours of a lower priority than that: they
    are expected to make way for the body being placed.  ``first_only`` stops at
    the first, for a caller that only asks whether the ground is clean.
    """
    kinds: set[str] = set()
    for other in hood.near(item):
        if other.priority < ignore_below or item.exempt_from(other):
            continue
        if item.overlap_with(other, rules.clearance) > 1e-3:
            kinds.add("overlap")
        if crown_conflict(item, other, rules.canopy_fraction) or crown_conflict(
            other, item, rules.canopy_fraction
        ):
            kinds.add("canopy")
        if kinds and first_only:
            return kinds
    kinds.update(
        violation.kind
        for violation in terrain_violations(
            [item], terrain, rules.road_margin, rules.rim_margin
        )
    )
    return kinds


def find_clean_spot(
    mover: Placeable,
    origin: tuple[float, float],
    hood: Neighbourhood,
    terrain: Terrain,
    rules: Rules,
    budget: float,
    ignore_below: int,
) -> bool:
    """Move a body to the nearest spot within its budget with no defect at all."""
    start = (mover.x, mover.z)
    for reach in [0.0, *search_rings(budget)]:
        for step in range(SEARCH_BEARINGS if reach > 0.0 else 1):
            angle = 2.0 * math.pi * step / SEARCH_BEARINGS
            x = round(
                origin[0] + reach * math.cos(angle) - mover.offset_x,
                POSITION_PRECISION,
            )
            z = round(
                origin[1] + reach * math.sin(angle) - mover.offset_z,
                POSITION_PRECISION,
            )
            mover.x, mover.z = x + mover.offset_x, z + mover.offset_z
            if not inside_map(terrain, mover.x, mover.z, 1.0):
                continue
            if not defect_kinds(
                mover, hood, terrain, rules, ignore_below, first_only=True
            ):
                return True
    mover.x, mover.z = start
    return False


def resize(item: Placeable, scale: float) -> None:
    item.half_x, item.half_z = prop_ground_half_extents(item.body_type, scale)
    if item.canopy_half is not None:
        item.canopy_half = prop_canopy_half_extents(item.body_type, scale)


def repair(
    items: list[Placeable],
    terrain: Terrain,
    rules: Rules,
    budgets: dict[str, float],
    max_passes: int = 4,
) -> int:
    """Move defective bodies, lowest priority first, onto clean ground.

    A body only moves to a spot where nothing is wrong with it, so a repair can
    never trade one defect for another.  A tree with no such spot is tried
    again a little smaller before it is left for the caller to drop.
    """
    hood = Neighbourhood(items)
    origins = {item.key: (item.x, item.z) for item in items}
    resolved = 0
    for _ in range(max_passes):
        progressed = False
        for mover in sorted(items, key=lambda item: (item.priority, item.key)):
            kinds = defect_kinds(mover, hood, terrain, rules)
            if not kinds or not may_step_aside(mover, kinds):
                continue
            budget = travel_budget_for(mover, budgets)
            if budget <= 0.0:
                continue
            ignore_below = PRIORITY_STRUCTURE_FILL if mover.kind == "structure" else 0
            if not defect_kinds(mover, hood, terrain, rules, ignore_below):
                continue
            before = (mover.x, mover.z)
            hood.remove(mover)
            found = find_clean_spot(
                mover,
                origins[mover.key],
                hood,
                terrain,
                rules,
                budget,
                ignore_below,
            )
            if not found and mover.canopy_half is not None:
                authored = float(mover.payload.get("scale", 1.0) or 1.0)
                for shrink in SHRINK_STEPS:
                    resize(mover, authored * shrink)
                    found = find_clean_spot(
                        mover,
                        origins[mover.key],
                        hood,
                        terrain,
                        rules,
                        min(budget, 4.0),
                        ignore_below,
                    )
                    if found:
                        mover.new_scale = round(authored * shrink, 2)
                        resize(mover, mover.new_scale)
                        break
                if not found:
                    resize(mover, authored)
            hood.add(mover)
            if found:
                mover.moved += math.hypot(mover.x - before[0], mover.z - before[1])
                progressed = True
                resolved += 1
        if not progressed:
            break
    return resolved


def trim_roads_out_of_anchors(
    map_data: dict, items: list[Placeable], road_margin: float
) -> int:
    """Pull a road's endpoint back out of the building it was routed to.

    Roads are generated to *reach* a settlement and are authored with the
    building's own centre as an endpoint, so the last few metres of every
    approach run through the hall it is meant to arrive at.  The building is
    where the designer put it, so the road is what gives way: the head or tail
    of the polyline is walked outward until it clears the body, and the vertex
    that was inside is replaced by the crossing point.  A road that cuts through
    an anchor *mid-route* is not trimmed -- that needs a reroute, not a trim --
    and is left to be reported.
    """
    anchors = [
        item
        for item in items
        if item.kind == "structure"
        and item.priority >= PRIORITY_ANCHOR
        and item.body_type not in WALL_TYPES
    ]
    if not anchors:
        return 0

    trimmed = 0
    roads = map_data.get("roads") or []
    for road in roads:
        points = road_points(road)
        if len(points) < 2:
            continue
        half_width = float(road.get("width", DEFAULT_ROAD_WIDTH)) * 0.5

        changed = False
        for from_head in (True, False):
            order = range(len(points)) if from_head else range(len(points) - 1, -1, -1)
            inside_count = 0
            for index in order:
                if not any(
                    anchor.contains_depth(
                        points[index][0], points[index][1], half_width + road_margin
                    )
                    > 0.0
                    for anchor in anchors
                ):
                    break
                inside_count += 1
            if inside_count == 0 or inside_count == len(points):
                continue
            end = points[0] if from_head else points[-1]
            if not any(
                anchor.contains_depth(end[0], end[1], 0.0) > ARRIVAL_DEPTH
                for anchor in anchors
            ) or meets_another_road(end, road, roads):
                continue

            keep = (
                points[inside_count]
                if from_head
                else points[len(points) - 1 - inside_count]
            )
            drop = (
                points[inside_count - 1]
                if from_head
                else points[len(points) - inside_count]
            )
            crossing = walk_out_of_anchors(
                keep, drop, anchors, half_width + road_margin
            )
            if crossing is None:
                continue
            if from_head:
                points = [crossing] + points[inside_count:]
            else:
                points = points[: len(points) - inside_count] + [crossing]
            changed = True

        if not changed:
            continue
        rounded = [[tidy(point[0]), tidy(point[1])] for point in points]
        if "start" in road:
            road["start"] = rounded[0]
        if "end" in road:
            road["end"] = rounded[-1]
        if road.get("waypoints"):
            road["waypoints"] = rounded
        trimmed += 1
    return trimmed


ROAD_JOIN_DISTANCE = 1.75
"""How close road centre lines must come to count as one network."""


def meets_another_road(point: list[float], road: dict, roads: list[dict]) -> bool:
    """Whether moving this end would break a junction."""
    return any(
        segment.distance(point[0], point[1]) <= ROAD_JOIN_DISTANCE
        for other in roads
        if other is not road
        for segment in polyline_segments([other], DEFAULT_ROAD_WIDTH, road_points)
    )


def tidy(value: float) -> float | int:
    """A coordinate written the way the maps author them: whole where it can be."""
    rounded = round(value, POSITION_PRECISION)
    return int(rounded) if rounded == int(rounded) else rounded


def walk_out_of_anchors(
    outside: list[float],
    inside: list[float],
    anchors: list[Placeable],
    reach: float,
) -> list[float] | None:
    """The first point on ``outside``->``inside`` that is still clear of them."""
    steps = 64
    for step in range(steps + 1):
        t = step / steps
        x = outside[0] + (inside[0] - outside[0]) * t
        z = outside[1] + (inside[1] - outside[1]) * t
        if any(anchor.contains_depth(x, z, reach) > 0.0 for anchor in anchors):
            if step == 0:
                return None
            previous = (step - 1) / steps
            return [
                outside[0] + (inside[0] - outside[0]) * previous,
                outside[1] + (inside[1] - outside[1]) * previous,
            ]
    return [inside[0], inside[1]]


def apply(items: list[Placeable]) -> int:
    changed = 0
    for item in items:
        if item.new_scale is not None:
            item.payload["scale"] = item.new_scale
        elif item.moved <= 0.0:
            continue
        item.payload[item.x_field] = tidy(item.x - item.offset_x)
        item.payload[item.z_field] = tidy(item.z - item.offset_z)
        changed += 1
    return changed


def audit(
    map_data: dict,
    path_name: str,
    clearance: float,
    road_margin: float,
    rim_margin: float,
    canopy_fraction: float,
    surface: SurfaceField | None = None,
    relief_tolerance: float = GROUND_RELIEF_TOLERANCE,
    ramp_coverage: float = RAMP_COVERAGE_TOLERANCE,
) -> tuple[list[Placeable], Terrain, list[Violation]]:
    items = collect(map_data, path_name)
    terrain = read_terrain(map_data, surface)
    terrain.relief_tolerance = relief_tolerance
    terrain.ramp_coverage = ramp_coverage
    found = [
        Violation("overlap", item, depth, other)
        for item, other, depth in find_overlaps(items, clearance)
    ]
    found.extend(find_canopy_intrusions(items, canopy_fraction))
    found.extend(terrain_violations(items, terrain, road_margin, rim_margin))
    found.extend(road_violations(map_data, terrain))
    found.sort(key=lambda entry: entry.depth, reverse=True)
    return items, terrain, found


def audit_map(
    args: argparse.Namespace,
    path_name: str,
    map_data: dict,
    surface: SurfaceField | None,
) -> tuple[list[Placeable], Terrain, list[Violation]]:
    """One map audited with the tolerances the command line asked for."""
    return audit(
        map_data,
        path_name,
        args.clearance,
        args.road_margin,
        args.rim_margin,
        args.canopy_overhang,
        surface,
        args.ground_relief,
        args.ramp_coverage,
    )


def finding_record(map_name: str, violation: Violation) -> dict:
    """One finding with everything needed to go and look at it."""

    def describe(item: Placeable) -> dict:
        return {
            "object": item.key,
            "id": str(item.payload.get("id") or ""),
            "type": item.body_type,
            "x": round(item.x - item.offset_x, 2),
            "z": round(item.z - item.offset_z, 2),
        }

    record = {
        "map": map_name,
        "category": violation.kind,
        **describe(violation.item),
        "depth": round(violation.depth, 2),
        "message": violation.describe(),
    }
    if violation.other is not None:
        record["other"] = describe(violation.other)
    return record


def report_line(record: dict) -> str:
    def label(entry: dict) -> str:
        name = f" {entry['id']}" if entry["id"] else ""
        return (
            f"{entry['object']}{name} ({entry['type']}) "
            f"at ({entry['x']}, {entry['z']})"
        )

    line = f"{record['map']}: {record['category']}: {label(record)}"
    if "other" in record:
        line += f" with {label(record['other'])}"
    return f"{line} depth {record['depth']}"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "maps",
        nargs="*",
        help="Map JSON files (default: every map in assets/maps).",
    )
    parser.add_argument(
        "--clearance",
        type=float,
        default=0.15,
        help="Extra gap demanded between two solid bodies, in world units.",
    )
    parser.add_argument(
        "--road-margin",
        type=float,
        default=ROAD_MARGIN,
        help="Verge a body must leave beyond the kerb.",
    )
    parser.add_argument(
        "--rim-margin",
        type=float,
        default=SLOPE_STRADDLE_MARGIN,
        help="How far a body may hang over the edge of a hill.",
    )
    parser.add_argument(
        "--canopy-overhang",
        type=float,
        default=CANOPY_OVERHANG_FRACTION,
        help="How far a tree's crown may lean over something built, as a share "
        "of the crown's own reach. Raise it to let trees crowd a camp; lower "
        "it to keep them off the tents entirely.",
    )
    parser.add_argument(
        "--max-travel",
        type=float,
        default=10.0,
        help="Furthest a prop may be nudged from where it was authored. The "
        "ladder always takes the shortest push that works, so raising this "
        "only changes the handful of props wedged in a dense camp; at 6 m "
        "eleven of them across assets/maps had nowhere legal to go.",
    )
    parser.add_argument(
        "--max-travel-structure",
        type=float,
        default=3.0,
        help="Furthest a fill building may be nudged. Kept short: a building is "
        "an authored anchor, and a long push relocates it across the plaza.",
    )
    parser.add_argument(
        "--max-travel-spawn",
        type=float,
        default=4.0,
        help="Furthest a unit spawn may be nudged, so it stays with its camp. "
        "Wide enough to step a front rank out of a river, which is the only "
        "thing that ever needs more than a metre.",
    )
    parser.add_argument(
        "--max-travel-anchor",
        type=float,
        default=6.0,
        help="Furthest an anchor building may be nudged to clear a road or a "
        "river. Anchors never move for each other; see may_step_aside.",
    )
    parser.add_argument("--max-passes", type=int, default=4)
    parser.add_argument(
        "--ground-relief",
        type=float,
        default=GROUND_RELIEF_TOLERANCE,
        help="How far the ground may break under one body, in metres, before "
        "the model is read as floating.",
    )
    parser.add_argument(
        "--ramp-coverage",
        type=float,
        default=RAMP_COVERAGE_TOLERANCE,
        help="The share of a footprint that may stand in a hill entrance.",
    )
    parser.add_argument(
        "--terrain-probe",
        help="Path to the terrain_probe binary. Found in build*/bin by default.",
    )
    parser.add_argument(
        "--surface",
        choices=("require", "auto", "off"),
        default="auto",
        help="Whether to measure the ground the engine actually builds. "
        "'require' fails if terrain_probe is missing, 'auto' warns and falls "
        "back to the authored hill ellipses, 'off' never runs the probe. Use "
        "'require' in a gate: the fallback cannot see a grown, rotated or "
        "gateway-cut hill and reports zero defects on maps that have hundreds.",
    )
    parser.add_argument(
        "--surface-cache",
        help="Directory for probe dumps (default: a terrain-probe directory "
        "under the system temporary directory).",
    )
    parser.add_argument(
        "--drop-unplaceable",
        action="store_true",
        help="Delete dressing -- world props and firecamps, never a structure "
        "or a spawn -- that no push could place. A generated map scatters more "
        "than its ground can hold, and a plant standing in a river is worse "
        "than no plant; the pushes run first and only what survives them is "
        "deleted.",
    )
    parser.add_argument(
        "--drop-crowded-buildings",
        action="store_true",
        help="Also delete a house or a colonnade bay that no push could place. "
        "Every deletion is listed; review them.",
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="Report defects and exit non-zero without writing anything.",
    )
    parser.add_argument(
        "--report",
        action="store_true",
        help="With --check, list every finding: map, category, object, world "
        "position and the other object where there is one.",
    )
    parser.add_argument(
        "--json",
        help="With --check, also write every finding to this file as JSON.",
    )
    parser.add_argument("--quiet", action="store_true")
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parent.parent
    paths = (
        [Path(entry) for entry in args.maps]
        if args.maps
        else sorted((repo_root / "assets" / "maps").glob("*.json"))
    )

    budgets = {
        "world_prop": args.max_travel,
        "firecamp": args.max_travel,
        "structure": args.max_travel_structure,
        "spawn": args.max_travel_spawn,
        "anchor": args.max_travel_anchor,
    }

    probe = None
    if args.surface != "off":
        try:
            probe = find_probe(args.terrain_probe)
        except ProbeUnavailable as error:
            if args.surface == "require":
                print(f"{error}", file=sys.stderr)
                return 1
            print(
                f"warning: {error}; slope is measured against the authored hill "
                f"ellipses, which cannot see a grown, rotated or gateway-cut "
                f"hill",
                file=sys.stderr,
            )
    cache_dir = Path(args.surface_cache) if args.surface_cache else None

    records: list[dict] = []
    total_before = 0
    total_remaining = 0
    total_moved = 0
    total_dropped = 0
    failed = False
    for path in paths:
        try:
            source = path.read_text()
            map_data = json.loads(source)
        except (OSError, json.JSONDecodeError) as error:
            print(f"{path}: cannot read ({error})", file=sys.stderr)
            failed = True
            continue
        if not isinstance(map_data, dict) or "grid" not in map_data:
            continue

        surface = None
        if probe is not None:
            try:
                surface = load_surface(path, probe, cache_dir)
            except ProbeUnavailable as error:
                print(f"{path.name}: {error}", file=sys.stderr)
                failed = True
                continue

        try:
            items, terrain, before = audit_map(args, path.name, map_data, surface)
        except MapContentError as error:
            print(error, file=sys.stderr)
            failed = True
            continue

        total_before += len(before)

        if args.check:
            found = [finding_record(path.name, violation) for violation in before]
            records.extend(found)
            if found:
                counts = Counter(record["category"] for record in found)
                summary = ", ".join(f"{k} {n}" for k, n in sorted(counts.items()))
                print(f"{path.name}: {len(found)} defect(s) ({summary})")
                if args.report:
                    for record in found:
                        print(f"  {report_line(record)}")
                elif not args.quiet:
                    for record in found[:12]:
                        print(f"  {report_line(record)}")
                    if len(found) > 12:
                        print(f"  ... {len(found) - 12} more (--report lists all)")
                total_remaining += len(found)
            continue

        if not before:
            continue

        trimmed = trim_roads_out_of_anchors(map_data, items, args.road_margin)
        if trimmed:
            terrain = read_terrain(map_data, surface)
            terrain.relief_tolerance = args.ground_relief
            terrain.ramp_coverage = args.ramp_coverage

        repair(
            items,
            terrain,
            Rules(
                args.clearance,
                args.road_margin,
                args.rim_margin,
                args.canopy_overhang,
            ),
            budgets,
            args.max_passes,
        )
        moved = apply(items)

        dropped = 0
        if args.drop_unplaceable or args.drop_crowded_buildings:
            items, _, survivors = audit_map(args, path.name, map_data, surface)
            gone = drop_unplaceable(
                map_data, items, survivors, args.drop_crowded_buildings
            )
            dropped = len(gone)
            if not args.quiet:
                for item in gone:
                    print(
                        f"  dropped {item.key} {item.name} ({item.body_type}) at "
                        f"({item.x:.1f}, {item.z:.1f})"
                    )

        remaining = len(audit_map(args, path.name, map_data, surface)[2])
        total_remaining += remaining
        total_moved += moved
        total_dropped += dropped
        path.write_text(canonical_json.dumps(map_data))
        report = (
            f"{path.name}: {len(before)} defect(s) -> {remaining} left, "
            f"{moved} object(s) nudged, {trimmed} road(s) trimmed"
        )
        print(f"{report}, {dropped} dressing dropped" if dropped else report)

    if args.check:
        if args.json:
            Path(args.json).write_text(json.dumps(records, indent=1) + "\n")
        print(f"total: {total_before} defect(s)")
        return 1 if (total_remaining or failed) else 0

    summary = (
        f"total: {total_before} defect(s) -> {total_remaining} left, "
        f"{total_moved} object(s) nudged"
    )
    print(f"{summary}, {total_dropped} dressing dropped" if total_dropped else summary)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
