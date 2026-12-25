"""A bridge has to stand on both banks of the water as the engine draws it."""

import copy
import importlib.util
import json
import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))

from map_bridges import Deck, Water, road_faults, shores, standing_faults
from map_water_geometry import value_noise, world_frame

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "soi_fix_map_bridges", ROOT / "scripts/fix-map-bridges.py"
)
FIX = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = FIX
SPEC.loader.exec_module(FIX)


def map_with(rivers, bridges=(), roads=()):
    return {
        "coord_system": "world",
        "grid": {"width": 200, "height": 200, "tile_size": 1.0},
        "rivers": [
            {"start": points[0], "end": points[-1], "waypoints": points, "width": 12}
            for points in rivers
        ],
        "bridges": [
            {"start": start, "end": end, "width": 8, "height": 0.5}
            for start, end in bridges
        ],
        "roads": [
            {
                "start": points[0],
                "end": points[-1],
                "waypoints": points,
                "width": 3,
                "style": "default",
            }
            for points in roads
        ],
    }


STRAIGHT = [[0, -80], [0, 80]]
BENT = [[-60, -40], [0, 0], [10, 70]]


def across(start_past_water, end_past_water, turn=0.0):
    """A deck over the straight river that ends so far past the water as drawn."""
    offset, half = Water.of(map_with([STRAIGHT])).reaches[0].section(80.0)
    axis = (math.cos(math.radians(turn)), math.sin(math.radians(turn)))
    first, last = half + start_past_water, half + end_past_water
    return Deck(
        (-offset - axis[0] * first, -axis[1] * first),
        (-offset + axis[0] * last, axis[1] * last),
        8.0,
    )


class BridgeRuleTest(unittest.TestCase):
    def faults(self, deck):
        return standing_faults(deck, Water.of(map_with([STRAIGHT])))

    def test_a_deck_from_bank_to_bank_is_right(self):
        self.assertEqual(self.faults(across(2.0, 2.0)), [])

    def test_a_deck_that_stops_at_the_waterline_ends_in_the_water(self):
        found = self.faults(across(-1.0, -1.0))
        self.assertEqual(len(found), 2)
        self.assertTrue(all("is in the water" in fault for fault in found), found)

    def test_one_end_short_names_that_end(self):
        (fault,) = self.faults(across(2.0, -1.0))
        self.assertIn("its end is in the water", fault)

    def test_a_deck_turned_against_the_river_is_reported(self):
        found = self.faults(across(5.0, 5.0, turn=25.0))
        self.assertTrue(any("off the shore" in fault for fault in found), found)

    def test_a_deck_that_runs_out_over_the_meadow_is_reported(self):
        (fault,) = self.faults(across(2.0, 15.0))
        self.assertIn("its end lies", fault)

    def test_a_deck_beside_the_river_crosses_nothing(self):
        (fault,) = self.faults(Deck((20.0, 0.0), (42.0, 0.0), 8.0))
        self.assertIn("does not cross", fault)

    def test_a_road_has_to_meet_both_ends(self):
        deck = Deck((-11.0, 0.0), (11.0, 0.0), 8.0)
        self.assertEqual(road_faults(deck, []), [])
        self.assertEqual(
            road_faults(deck, [[(-60.0, 0.0), (-11.0, 0.0)]]),
            ["no road reaches its end"],
        )


class BridgeRepairTest(unittest.TestCase):
    def repaired(self, map_data):
        done = FIX.repair(map_data, "test")
        crossings = FIX.Crossings(map_data)
        for index in range(len(crossings.decks)):
            self.assertEqual(crossings.standing_faults(index), [])
            self.assertEqual(crossings.road_faults(index), [])
        again = copy.deepcopy(map_data)
        self.assertEqual(FIX.repair(again, "test"), [])
        self.assertEqual(again, map_data)
        return done, crossings

    def test_a_short_turned_bridge_and_its_roads_are_set_right(self):
        map_data = map_with(
            [STRAIGHT],
            [([-5, -4], [5, 4])],
            [[[-60, -30], [-5, -4]], [[5, 4], [60, 30]]],
        )
        done, crossings = self.repaired(map_data)
        self.assertEqual(len(done), 1)
        for shore in shores(crossings.decks[0], crossings.water):
            self.assertLess(abs(shore.skew), 4.0)
        self.assertEqual(json.dumps(map_data["roads"][0]["start"]), "[-60, -30]")
        self.assertEqual(json.dumps(map_data["roads"][1]["end"]), "[60, 30]")

    def test_a_bridge_in_a_bend_stands_square_to_both_shores(self):
        map_data = map_with(
            [BENT], [([-3, 4], [3, -4])], [[[-40, 60], [-3, 4]], [[3, -4], [60, -60]]]
        )
        self.repaired(map_data)

    def test_a_bridge_without_a_road_is_tied_to_the_one_that_passes_it(self):
        deck = across(2.0, 2.0)
        bank_road = deck.end[0] + 7.0
        map_data = map_with(
            [STRAIGHT],
            [([*deck.start], [*deck.end])],
            [[[-60, 0], [*deck.start]], [[bank_road, -60], [bank_road, 60]]],
        )
        self.repaired(map_data)
        self.assertEqual(len(map_data["roads"]), 3)
        self.assertEqual(map_data["bridges"][0]["end"], [*deck.end])

    def test_a_bridge_makes_room_for_a_building(self):
        deck = across(-1.0, -1.0)
        map_data = map_with([STRAIGHT], [([*deck.start], [*deck.end])])
        map_data["structures"] = [{"type": "home", "x": deck.end[0] + 6.0, "z": 0.0}]
        _, crossings = self.repaired(map_data)
        self.assertTrue(crossings.room_for(0, "test")(crossings.decks[0]))
        self.assertGreater(abs(crossings.decks[0].at(0.0)[1]), 3.0)

    def test_grid_coordinates_come_back_as_they_were_written(self):
        to_world, to_map = world_frame({"grid": {"width": 101, "height": 61}})
        self.assertEqual(to_world([50, 30]), [0.0, 0.0])
        self.assertEqual(to_map(to_world([12.5, 7.25])), [12.5, 7.25])


class ShippedBridgesTest(unittest.TestCase):
    def test_the_noise_is_the_engines(self):
        """`Render::Ground::value_noise` at three places, computed by the engine."""
        for x, z, value in (
            (0.25, 0.75, 0.277181),
            (-13.4, 88.2, 0.618048),
            (210.6, -97.1, 0.558533),
        ):
            self.assertAlmostEqual(value_noise(x, z), value, places=5)

    def test_every_map_bridge_reads_as_a_deck(self):
        for path in sorted((ROOT / "assets/maps").glob("map_*.json")):
            map_data = json.loads(path.read_text(encoding="utf-8"))
            crossings = FIX.Crossings(map_data)
            self.assertEqual(len(crossings.decks), len(map_data.get("bridges") or []))


if __name__ == "__main__":
    unittest.main()
