"""Repair bounds and collision checks must agree with authored map coordinates."""

import importlib.util
import math
import sys
import unittest
from array import array
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "soi_map_prop_repair", ROOT / "scripts/fix-map-prop-overlaps.py"
)
REPAIR = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = REPAIR
SPEC.loader.exec_module(REPAIR)


class MapPropRepairTest(unittest.TestCase):
    def body(self, x=0.0, z=0.0, half_x=1.0, half_z=1.0, rotation=0.0):
        return REPAIR.Placeable(
            key="prop",
            kind="world_prop",
            name="tent",
            x=x,
            z=z,
            half_x=half_x,
            half_z=half_z,
            priority=1,
            rotation=rotation,
        )

    def spot(self, terrain, x, z):
        return REPAIR.inside_map(terrain, x, z, 1.0)

    def test_world_map_repairs_accept_both_sides_of_the_origin(self):
        terrain = REPAIR.read_terrain(
            {
                "coord_system": "world",
                "grid": {"width": 40, "height": 30, "tile_size": 2.0},
            }
        )
        self.assertTrue(self.spot(terrain, -20.0, -10.0))
        self.assertTrue(self.spot(terrain, 20.0, 10.0))
        for x, z in [(-40.0, 0.0), (40.0, 0.0), (0.0, -30.0), (0.0, 30.0)]:
            self.assertFalse(self.spot(terrain, x, z))

    def test_grid_map_repairs_keep_positive_bounds(self):
        terrain = REPAIR.read_terrain({"grid": {"width": 40, "height": 30}})
        self.assertTrue(self.spot(terrain, 20.0, 10.0))
        self.assertFalse(self.spot(terrain, -20.0, 10.0))
        self.assertFalse(self.spot(terrain, 40.0, 10.0))

    def test_collision_culling_preserves_rotated_corners(self):
        timber = self.body(half_x=10.0, rotation=math.pi / 4)
        corner = self.body(7.4, 7.4)
        self.assertGreater(timber.overlap_with(corner, 0.15), 0.0)
        self.assertGreater(
            REPAIR.Segment(7.0, 7.0, 8.0, 7.0, 0.25).depth_into(timber, 0.0), 0.0
        )
        self.assertLessEqual(timber.overlap_with(self.body(100.0, 100.0), 0.15), 0.0)
        self.assertLessEqual(
            REPAIR.Segment(100.0, 100.0, 110.0, 100.0, 1.0).depth_into(timber, 0.0), 0.0
        )

    def test_road_trim_clears_authored_endpoints_in_both_formats(self):
        anchor = self.body(half_x=2.0, half_z=2.0)
        anchor.kind = "structure"
        anchor.priority = REPAIR.PRIORITY_ANCHOR
        for waypoints in (None, [[0, 6], [0, 8]]):
            with self.subTest(waypoints=waypoints):
                road = {"start": [0, 0], "end": [0, 10], "width": 2}
                if waypoints is not None:
                    road["waypoints"] = waypoints
                data = {"roads": [road]}
                before = REPAIR.collect_roads(data)
                self.assertGreater(before[0].depth_into(anchor, 0.0), 0.0)
                self.assertEqual(before[-1].z2, 10.0)
                self.assertEqual(
                    REPAIR.trim_roads_out_of_anchors(data, [anchor], 0.0), 1
                )
                after = REPAIR.collect_roads(data)
                self.assertLessEqual(after[0].depth_into(anchor, 0.0), 0.0)
                self.assertEqual(after[-1].z2, 10.0)
                self.assertEqual(road["start"][1], after[0].z1)
                self.assertEqual(
                    REPAIR.trim_roads_out_of_anchors(data, [anchor], 0.0), 0
                )

    def test_wall_defenders_may_overlap_their_supporting_wall(self):
        wall = self.body()
        wall.kind = "structure"
        wall.body_type = "wall_segment"
        defender = REPAIR.collect(
            {"spawns": [{"id": "archers", "type": "archer", "on_wall": True}]},
            "map.json",
        )[0]
        self.assertTrue(wall.exempt_from(defender))
        self.assertTrue(defender.exempt_from(wall))
        defender.payload["on_wall"] = False
        self.assertFalse(wall.exempt_from(defender))
        defender.payload["on_wall"] = True
        wall.body_type = "barracks"
        self.assertFalse(wall.exempt_from(defender))

    def test_cleanup_preserves_capturable_landmarks(self):
        data = {
            "world_props": [
                {"type": kind, "x": 0, "z": 0}
                for kind in ["magic_shrine", "cursed_gold_vein", "tent"]
            ]
        }
        items = REPAIR.collect(data, "map.json")
        violations = [REPAIR.Violation("slope", item, 1.0) for item in items]
        self.assertEqual(len(REPAIR.drop_unplaceable(data, items, violations)), 1)
        self.assertEqual(
            [prop["type"] for prop in data["world_props"]],
            ["magic_shrine", "cursed_gold_vein"],
        )
        self.assertEqual(len(items), 2)

    def test_repair_only_moves_a_body_onto_clean_ground(self):
        data = {
            "world_props": [{"type": "tent", "x": 20.0, "z": 20.0}],
            "structures": [
                {"type": "temple", "x": 21.0, "z": 20.0},
                {"type": "temple", "x": 11.0, "z": 20.0},
            ],
        }
        items = REPAIR.collect(data, "map.json")
        budgets = {
            "world_prop": 12.0,
            "firecamp": 12.0,
            "structure": 0.0,
            "spawn": 0.0,
            "anchor": 0.0,
        }
        REPAIR.repair(items, REPAIR.Terrain(), REPAIR.Rules(), budgets)
        REPAIR.apply(items)
        _, _, found = audit(data)
        self.assertEqual(found, [])


def audit(data, clearance=0.15, surface=None):
    return REPAIR.audit(
        data,
        "map.json",
        clearance,
        REPAIR.ROAD_MARGIN,
        REPAIR.SLOPE_STRADDLE_MARGIN,
        REPAIR.CANOPY_OVERHANG_FRACTION,
        surface=surface,
    )


def world(**entries):
    return {"coord_system": "world", "grid": {"width": 200, "height": 200}, **entries}


def kinds(data, surface=None):
    return sorted(violation.kind for violation in audit(data, surface=surface)[2])


def tent(x, z):
    return {"type": "tent", "x": x, "z": z}


class WaterTest(unittest.TestCase):
    LAKE = {"x": 0, "z": 0, "width": 40, "depth": 10, "shape": "round"}

    def test_a_lake_is_as_wide_and_as_deep_as_it_is_authored(self):
        def found(x, z, **lake):
            return kinds(world(lakes=[{**self.LAKE, **lake}], world_props=[tent(x, z)]))

        self.assertEqual(found(17, 0), ["water"])
        self.assertEqual(found(0, 10), [])
        self.assertEqual(found(0, 17, rotation=90), ["water"])
        self.assertEqual(found(17, 0, rotation=90), [])

    def test_a_body_with_only_its_edge_in_a_lake_is_wet(self):
        data = world(lakes=[self.LAKE], world_props=[tent(21.8, 0)])
        self.assertEqual(kinds(data), ["water"])

    def test_lake_terrain_is_a_lake_too(self):
        data = world(terrain=[{"type": "lake", **self.LAKE}], world_props=[tent(0, 0)])
        self.assertEqual(kinds(data), ["water"])

    def road_beside_the_river(self, **extra):
        return world(
            rivers=[{"start": [0, -40], "end": [0, 40], "width": 10}],
            roads=[{"start": [6.5, -10], "end": [6.5, 10], "width": 4}],
            **extra,
        )

    def test_a_road_edge_entering_water_is_found(self):
        self.assertEqual(kinds(self.road_beside_the_river()), ["crossing"])

    def test_a_ford_or_a_bridge_at_the_crossing_covers_it(self):
        across = world(
            rivers=[{"start": [0, -40], "end": [0, 40], "width": 6}],
            roads=[{"start": [-20, 0], "end": [20, 0], "width": 4}],
        )
        self.assertEqual(kinds(across), ["crossing"])
        ford = {**across, "fords": [{"position": [0, 0], "length": 7}]}
        self.assertEqual(kinds(ford), [])
        elsewhere = {**across, "fords": [{"position": [0, 30], "length": 7}]}
        self.assertEqual(kinds(elsewhere), ["crossing"])
        bridge = {
            **across,
            "bridges": [{"start": [-6, 0], "end": [6, 0], "width": 6}],
        }
        self.assertEqual(kinds(bridge), [])

    def test_only_plaza_paving_may_run_under_an_ornamental_pool(self):
        pool = {**self.LAKE, "shape": "basin", "calm": True}

        def found(lake, **road):
            road = {"start": [-30, 0], "end": [30, 0], "width": 4, **road}
            return kinds(world(lakes=[lake], roads=[road]))

        self.assertEqual(found(pool, plaza=True), [])
        self.assertEqual(found(pool), ["crossing"])
        self.assertEqual(found({**pool, "calm": False}, plaza=True), ["crossing"])

    def test_a_curtain_wall_may_be_carried_over_a_brook_but_not_end_in_it(self):
        def found(end_x, width):
            wall = {
                "type": "wall_segment",
                "start": [-12, 0],
                "end": [end_x, 0],
                "width": 2,
            }
            brook = {"start": [0, -40], "end": [0, 40], "width": width}
            return kinds(world(rivers=[brook], structures=[wall]))

        self.assertEqual(found(12, 3), [])
        self.assertEqual(found(0, 3), ["water"])
        self.assertEqual(found(12, 10), ["water"])


class CliffTest(unittest.TestCase):
    ACROSS = {"start": [-40, 0], "end": [40, 0], "width": 4}

    def found(self, **entries):
        """What the audit says when nobody can walk the 20 m in the map's middle."""
        size = 200
        cells = size * size
        ground = REPAIR.SurfaceField(
            width=size,
            height=size,
            tile_size=1.0,
            heights=array("f", bytes(4 * cells)),
            entrances=bytes(cells),
            origin=size * 0.5 - 0.5,
            walkable=bytes(not 90 <= cell % size < 110 for cell in range(cells)),
        )
        return kinds(world(**entries), ground)

    def test_a_road_over_ground_nobody_can_walk_is_found(self):
        self.assertEqual(self.found(roads=[self.ACROSS]), ["cliff"])

    def test_a_road_beside_it_or_on_a_bridge_over_it_is_fine(self):
        beside = {"start": [-15, -40], "end": [-15, 40], "width": 4}
        bridge = {"start": [-12, 0], "end": [12, 0], "width": 6}
        self.assertEqual(self.found(roads=[beside]), [])
        self.assertEqual(self.found(roads=[self.ACROSS], bridges=[bridge]), [])


class StructureTest(unittest.TestCase):
    def test_buildings_are_measured_at_the_size_the_engine_draws(self):
        body = REPAIR.building_body("home")
        self.assertAlmostEqual(body.width, 2.36 * 1.8, places=2)

    def test_wall_bodies_use_world_dimensions_including_both_gate_towers(self):
        panel = REPAIR.building_body("wall_segment")
        self.assertAlmostEqual(panel.width, 2.0)
        self.assertAlmostEqual(panel.depth, 0.96)
        gate = REPAIR.building_body("wall_gate")
        self.assertAlmostEqual(gate.width, 10.8)
        self.assertAlmostEqual(gate.depth, 2.4)

    def test_gate_towers_block_spawns_along_the_wall(self):
        gate = {"type": "wall_gate", "x": 0, "z": 0, "rotation": 0}
        spawn = {"type": "civilian", "x": 4.2, "z": 0}
        data = world(structures=[gate], spawns=[spawn])
        self.assertEqual(kinds(data), ["overlap"])
        gate["rotation"] = 90
        self.assertEqual(kinds(data), [])

    def test_turning_a_building_turns_its_footprint(self):
        def found(rotation):
            return kinds(
                world(
                    structures=[
                        {"type": "temple", "x": 0, "z": 0, "rotation": rotation}
                    ],
                    world_props=[tent(0.0, 6.2)],
                )
            )

        self.assertEqual(found(0), [])
        self.assertEqual(found(90), ["overlap"])

    def test_a_curved_row_may_touch_but_a_stacked_pair_may_not(self):
        def row(x, z, turn):
            return world(
                structures=[
                    {"type": "home", "x": 0, "z": 0},
                    {"type": "home", "x": x, "z": z, "rotation": turn},
                ]
            )

        self.assertEqual(kinds(row(4.3, 0, 12)), [])
        self.assertEqual(kinds(row(2.5, 0, 12)), ["overlap"])

    def test_only_a_road_that_ends_at_a_building_may_touch_it(self):
        def street(end_z):
            return world(
                structures=[{"type": "temple", "x": 0, "z": 0}],
                roads=[{"start": [0, 30], "end": [0, end_z], "width": 4}],
            )

        self.assertEqual(kinds(street(3.0)), [])
        self.assertEqual(kinds(street(-30.0)), ["road"])

    def test_a_road_passes_a_wall_only_through_a_gate(self):
        def street(end_z, *walls):
            return kinds(
                world(
                    structures=list(walls),
                    roads=[{"start": [0, 30], "end": [0, end_z], "width": 4}],
                )
            )

        def wall(start_x, end_x):
            return {"type": "wall_segment", "start": [start_x, 0], "end": [end_x, 0]}

        gate = {"type": "wall_gate", "x": 0, "z": 0, "rotation": 0}
        self.assertEqual(street(-30, wall(-20, 20)), ["wall"])
        self.assertEqual(street(-30, wall(-20, -4), gate, wall(4, 20)), [])
        self.assertEqual(street(1, wall(-20, 20)), [])

    def test_only_square_furniture_may_stand_on_a_plaza(self):
        def on_paving(kind, plaza):
            road = {"start": [-10, 0], "end": [10, 0], "width": 10, "plaza": plaza}
            return kinds(
                world(roads=[road], world_props=[{"type": kind, "x": 0, "z": 0}])
            )

        self.assertEqual(on_paving("statue", True), [])
        self.assertEqual(on_paving("statue", False), ["road"])
        self.assertEqual(on_paving("tent", True), ["road"])
        self.assertEqual(on_paving("palm_tree", True), [])
        self.assertEqual(on_paving("palm_tree", False), ["road"])

    def test_stalls_and_a_fountain_stand_in_the_open_of_a_square(self):
        def on_paving(style, plaza):
            road = {"start": [-10, 0], "end": [10, 0], "width": 10, "plaza": plaza}
            market = {"type": "marketplace", "id": "m", "x": 0, "z": 0}
            if style:
                market["style"] = style
            return kinds(world(roads=[road], structures=[market]))

        self.assertEqual(on_paving("stalls", True), [])
        self.assertEqual(on_paving("fountain", True), [])
        self.assertEqual(on_paving("fountain", False), ["road"])
        self.assertEqual(on_paving("", True), ["road"])
        self.assertEqual(on_paving("portico", True), ["road"])


class ReportTest(unittest.TestCase):
    def test_a_finding_names_both_objects_and_where_they_are(self):
        data = world(
            structures=[{"type": "home", "id": "villa", "x": 5, "z": 5}],
            world_props=[tent(6, 5)],
        )
        violation = audit(data)[2][0]
        line = REPAIR.report_line(REPAIR.finding_record("town.json", violation))
        for part in ("town.json", "overlap", "world_props[0]", "villa", "(6.0, 5.0)"):
            self.assertIn(part, line)
