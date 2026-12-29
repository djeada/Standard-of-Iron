#include <QJsonArray>
#include <QJsonObject>
#include <QVector3D>

#include <gtest/gtest.h>
#include <set>
#include <vector>

#include "game/core/component_structures.h"
#include "game/core/wall_walk_geometry.h"
#include "game/map/map_definition.h"
#include "game/map/shoreline.h"
#include "game/map/terrain.h"
#include "game/map/terrain_service.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/nation_id.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/units/building_body.h"
#include "game/units/landmark_walk.h"
#include "game/util/box_walk.h"
#include "game/visuals/town_layout.h"
#include "tests/support/houses.h"

namespace {

using Game::Map::WorldProp;
namespace LedGround = Game::Systems::LedGround;

constexpr float k_body = LedGround::k_body_radius;
constexpr float k_step = LedGround::k_step_height;

auto prop_at(WorldProp::Type type, float x, float scale) -> WorldProp {
  WorldProp prop;
  prop.type = type;
  prop.x = x;
  prop.z = 0.0F;
  prop.scale = scale;
  return prop;
}

class DrawnGroundTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Systems::NavGrid::initialize(64, 64);
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
  }

  // Builds a house of this kind and returns the middle of its lot.
  static auto raise_home(Game::Systems::NationID nation, int variant) -> QVector3D {
    Engine::Core::BuildingComponent lot;
    lot.original_nation_id = nation;
    float const x = TestSupport::home_lot_x(
        0.0F, [variant](int built) { return built == variant; });
    Game::Systems::BuildingCollisionRegistry::instance().register_building(
        90U, "home", x, 0.0F, 1, 0.0F, &lot);
    return {x, 0.0F, 0.0F};
  }

  static void lay_out(const std::vector<WorldProp>& props) {
    Game::Map::MapDefinition map;
    map.coordSystem = Game::Map::CoordSystem::World;
    map.grid.width = 64;
    map.grid.height = 64;
    map.grid.tile_size = 1.0F;
    map.biome.procedural_trees_enabled = false;
    map.biome.procedural_boulders_enabled = false;
    map.biome.procedural_iron_ore_enabled = false;
    map.world_props = props;
    Game::Map::TerrainService::instance().initialize(map);
  }
};

auto river_with_a_bridge() -> Game::Map::TerrainHeightMap {
  Game::Map::TerrainHeightMap terrain(96, 96, 1.0F);
  terrain.build_from_features({});
  terrain.add_river_segments(
      {Game::Map::RiverSegment{{-48.0F, 0.0F, 0.0F}, {48.0F, 0.0F, 0.0F}, 9.0F}});
  terrain.add_bridges(
      {Game::Map::Bridge{{0.0F, 0.0F, -9.0F}, {0.0F, 0.0F, 9.0F}, 8.0F, 0.7F}});
  return terrain;
}

} // namespace

TEST_F(DrawnGroundTest, AStoneIsGroundOrAnObstacleByHowHighHisFeetAre) {
  auto const stone = prop_at(WorldProp::Type::Boulder, 0.0F, 1.1F);
  auto const walking = Game::Map::world_prop_footing(stone, 0.0F, 0.3F, k_body, k_step);
  EXPECT_GT(walking.depth, 0.0F) << "a stone to his thigh is not a step";

  auto const jumping =
      Game::Map::world_prop_footing(stone, 0.0F, 0.3F, k_body, k_step + 0.5F);
  EXPECT_LE(jumping.depth, 0.0F) << "he cannot land on a stone he has jumped";
  EXPECT_GT(jumping.top, 0.2F);
}

TEST_F(DrawnGroundTest, ASmallStoneRisesUnderHimWithoutAnEdge) {
  auto const stone = prop_at(WorldProp::Type::Boulder, 0.0F, 0.5F);
  float previous = 0.0F;
  for (float z = -1.5F; z <= 0.0F; z += 0.05F) {
    auto const footing = Game::Map::world_prop_footing(stone, 0.0F, z, k_body, k_step);
    EXPECT_LE(footing.depth, 0.0F);
    EXPECT_GE(footing.top, previous);
    EXPECT_LT(footing.top - previous, 0.06F) << "a kerb at z = " << z;
    previous = footing.top;
  }
  EXPECT_GT(previous, 0.1F);
}

TEST_F(DrawnGroundTest, ARotatedCartHasSeparateLandingsOnItsLoadAndCover) {
  auto cart = prop_at(WorldProp::Type::SupplyCart, 0.0F, 1.1F);
  cart.rotation = 1.57079633F;
  lay_out({cart});
  float const scale = Game::Map::world_prop_render_scale(cart.type) * cart.scale;
  float const cover_x = 0.4F * scale;
  float const load_x = -0.42F * scale;
  float const rear = LedGround::surface_height(cover_x, 0.0F);
  float const front = LedGround::surface_height(load_x, 0.0F);
  EXPECT_GT(LedGround::contact(cover_x, 0.0F, k_body, rear).depth, 0.0F);
  EXPECT_FALSE(LedGround::ledge_height(cover_x, 0.0F, k_body, rear, 1.7F));
  auto const cover = LedGround::ledge_height(cover_x, 0.0F, k_body, rear, 2.0F);
  auto const load = LedGround::ledge_height(load_x, 0.0F, k_body, front, 1.7F);
  ASSERT_TRUE(cover);
  ASSERT_TRUE(load);
  EXPECT_NEAR(*cover - rear, 1.385F * scale, 0.001F);
  EXPECT_NEAR(*load - front, 1.176F * scale, 0.001F);
  EXPECT_FLOAT_EQ(LedGround::contact(cover_x, 0.0F, k_body, *cover).support, *cover);
  // There is no phantom platform behind the bed. The route planner still
  // reserves the whole cart and its shafts, even when turned across a street.
  float const behind = 1.1F * scale;
  EXPECT_FLOAT_EQ(LedGround::contact(behind, 0.0F, k_body, *cover).support,
                  LedGround::surface_height(behind, 0.0F));
  EXPECT_TRUE(Game::Map::world_prop_blocks_navigation_at(
      cart.type, cart.scale, cart.rotation, behind, 0.0F));
  EXPECT_GT(Game::Map::world_prop_walker_overlap_depth(
                cart.type, cart.scale, 0.0F, 0.0F, cart.rotation, behind, 0.0F, k_body),
            0.0F);
}

TEST_F(DrawnGroundTest, BrokenWallsHaveStepsButUprightColumnsStillBlockTheClimb) {
  lay_out({prop_at(WorldProp::Type::Ruins, 0.0F, 1.0F)});
  float const scale = Game::Map::world_prop_render_scale(WorldProp::Type::Ruins);
  auto const landing = [scale](float x, float z, float reach) {
    float const ground = LedGround::surface_height(x * scale, z * scale);
    auto top = LedGround::ledge_height(x * scale, z * scale, k_body, ground, reach);
    if (top) {
      *top -= ground;
    }
    return top;
  };
  auto const low = landing(0.22F, -0.40F, 1.6F);
  auto const cap = landing(0.30F, 0.38F, 3.35F);
  ASSERT_TRUE(low);
  ASSERT_TRUE(cap);
  EXPECT_NEAR(*low, 0.52F * scale, 0.001F);
  EXPECT_NEAR(*cap, 1.08F * scale, 0.001F);
  EXPECT_FALSE(landing(-0.4F, -0.40F, 3.35F));
  EXPECT_FALSE(landing(-0.54F, -0.10F, 8.0F));
  EXPECT_FLOAT_EQ(LedGround::contact(0.0F, 0.0F, k_body, 0.0F).depth, 0.0F);
}

TEST_F(DrawnGroundTest, TheGapBetweenTwoTreesIsOpenAndTheirTrunksAreNot) {
  lay_out({prop_at(WorldProp::Type::PineTree, -0.7F, 1.0F),
           prop_at(WorldProp::Type::PineTree, 0.7F, 1.0F)});
  EXPECT_LE(LedGround::contact(0.0F, 0.0F, k_body, 0.0F).depth, 0.0F);
  EXPECT_GT(LedGround::contact(0.7F, 0.0F, k_body, 0.0F).depth, 0.0F);
  EXPECT_GT(LedGround::contact(0.7F, 0.0F, k_body, 1.5F).depth, 0.0F)
      << "a tree is not something he jumps over";
  EXPECT_FALSE(LedGround::ledge_height(0.7F, 0.0F, k_body, 0.0F, 6.0F));
}

TEST_F(DrawnGroundTest, WaterIsMeasuredFromTheBankThatIsDrawn) {
  auto const terrain = river_with_a_bridge();
  constexpr float k_shallows = 0.5F;
  constexpr float k_clear_of_the_bridge = 20.0F;
  auto const section = Game::Map::river_drawn_cross_section(
      terrain.get_river_segments().front(), (k_clear_of_the_bridge + 48.0F) / 96.0F);
  float const bank = section.center.z() - section.half_width;

  auto const waters = Game::Map::waters_of(terrain);
  EXPECT_LT(Game::Map::water_reach(waters, k_clear_of_the_bridge, bank - 0.3F), 0.0F)
      << "the dry bank counts as water";
  EXPECT_GT(Game::Map::water_reach(waters, k_clear_of_the_bridge, bank + 0.3F), 0.0F);
  EXPECT_LE(Game::Map::open_water_depth(
                terrain, k_clear_of_the_bridge, bank + 0.3F, k_shallows),
            0.0F)
      << "he may wet his feet";
  EXPECT_GT(Game::Map::open_water_depth(
                terrain, k_clear_of_the_bridge, bank + 1.5F, k_shallows),
            0.0F);
}

TEST_F(DrawnGroundTest, TheDeckOfABridgeIsNotOpenWater) {
  auto const terrain = river_with_a_bridge();
  EXPECT_LE(Game::Map::open_water_depth(terrain, 0.0F, 0.0F, 0.5F), 0.0F);
  EXPECT_LE(Game::Map::open_water_depth(terrain, 2.5F, 0.0F, 0.5F), 0.0F)
      << "an invisible wall stands on the deck";
  EXPECT_GT(Game::Map::open_water_depth(terrain, 8.0F, 0.0F, 0.5F), 0.0F);
}

TEST_F(DrawnGroundTest, TheRoofTurnsWithTheHouseAndLeavesTheStreetBlockedForOrders) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  registry.register_building(91U, "home", 0.0F, 2.0F, 1, 90.0F);
  EXPECT_GT(LedGround::contact(0.0F, 2.0F, k_body, 0.0F).depth, 0.0F);
  EXPECT_FALSE(LedGround::ledge_height(0.0F, 2.0F, k_body, 0.0F, 1.0F));
  auto const ridge = LedGround::ledge_height(0.0F, 2.0F, k_body, 0.0F, 4.0F);
  ASSERT_TRUE(ridge);
  EXPECT_NEAR(*ridge, 3.26F, 0.01F);
  EXPECT_FLOAT_EQ(LedGround::contact(1.0F, 2.0F, k_body, *ridge).support, *ridge);
  float const eave = LedGround::contact(0.0F, 3.5F, k_body, *ridge).support;
  EXPECT_LT(eave, *ridge - 0.4F);
  EXPECT_GT(eave, 1.8F);
  EXPECT_FALSE(
      Game::Systems::NavGrid::is_world_position_walkable({0.0F, *ridge, 2.0F}));

  auto const state = registry.capture_checkpoint();
  registry.unregister_building(91U);
  EXPECT_FLOAT_EQ(LedGround::contact(0.0F, 3.5F, k_body, *ridge).support, 0.0F);
  ASSERT_TRUE(registry.restore_checkpoint(state));
  EXPECT_FLOAT_EQ(LedGround::contact(0.0F, 3.5F, k_body, *ridge).support, eave);
}

TEST_F(DrawnGroundTest, OnAFlatRoofHeStepsOnTheParapetAndTheRoomsStopHim) {
  auto const house = raise_home(Game::Systems::NationID::Carthage, 2);
  auto const at = [&](float x, float z, float feet) {
    return LedGround::contact(house.x() + x, house.z() + z, k_body, feet);
  };
  auto const deck = LedGround::ledge_height(house.x() + 0.9F, 0.9F, k_body, 0.0F, 4.0F);
  ASSERT_TRUE(deck);
  EXPECT_NEAR(*deck, 2.38F, 0.01F);

  auto const parapet = at(0.9F, 1.72F, *deck);
  EXPECT_FLOAT_EQ(parapet.depth, 0.0F) << "a knee-high parapet is a wall";
  EXPECT_NEAR(parapet.support, *deck + 0.41F, 0.01F);

  // The head of the stairs is something to vault, the room beside it to climb.
  constexpr float k_front_of_stair_head = -0.342F;
  EXPECT_FLOAT_EQ(at(0.86F, -0.83F, *deck).depth, k_body);
  auto const beside = at(0.86F, k_front_of_stair_head + 0.14F, *deck + 0.05F);
  EXPECT_NEAR(beside.depth, 0.10F, 0.01F);
  EXPECT_NEAR(beside.support, *deck, 0.01F) << "he falls through the deck beside it";
  EXPECT_FLOAT_EQ(at(0.86F, k_front_of_stair_head + 0.26F, *deck).depth, 0.0F);
  auto const over = [&](float x, float z, float reach) {
    return LedGround::ledge_height(house.x() + x, z, k_body, *deck, reach);
  };
  auto const stair_head = over(0.86F, -0.83F, 1.0F);
  auto const room = over(-0.72F, -0.86F, 1.5F);
  ASSERT_TRUE(stair_head && room);
  EXPECT_NEAR(*stair_head, *deck + 0.77F, 0.01F);
  EXPECT_NEAR(*room, *deck + 1.21F, 0.01F);
  EXPECT_FALSE(over(-0.72F, -0.86F, 1.0F));
}

TEST_F(DrawnGroundTest, HisHandsMeetAHouseWhereItsWallIsDrawn) {
  auto const house = raise_home(Game::Systems::NationID::Carthage, 0);
  constexpr float k_drawn_wall = Game::Visuals::Town::TerraceLot::k_walls * 1.8F;
  auto const depth_before = [&](float gap) {
    return LedGround::contact(house.x(), k_drawn_wall + k_body + gap, k_body, 0.0F)
        .depth;
  };
  EXPECT_NEAR(depth_before(-0.05F), 0.05F, 0.005F);
  EXPECT_FLOAT_EQ(depth_before(0.02F), 0.0F) << "air stops him in front of the wall";
}

TEST_F(DrawnGroundTest, HisFeetAreOnTheirWayUpBeforeTheyReachAStep) {
  auto const house = raise_home(Game::Systems::NationID::Carthage, 0);
  constexpr float k_deck = 2.38F;
  constexpr float k_step_edge = 1.611F;
  QVector3D const onward(0.0F, 0.0F, 1.0F);
  float previous = k_deck;
  for (float z = 0.9F; z < k_step_edge + 0.1F; z += 0.02F) {
    auto const spot = house + QVector3D(0.9F, 0.0F, z);
    float const height = LedGround::footing(spot, onward, k_deck).height;
    EXPECT_GE(height, previous - 0.001F) << "his feet dip at z = " << z;
    EXPECT_LT(height - previous, 0.15F) << "his feet jump at z = " << z;
    previous = height;
  }
  EXPECT_NEAR(previous, k_deck + 0.41F, 0.01F);
  EXPECT_NEAR(
      LedGround::footing(house + QVector3D(0.9F, 0.0F, 1.5F), -onward, k_deck).height,
      k_deck,
      0.01F)
      << "a step behind him lifts his feet";
}

TEST_F(DrawnGroundTest, TheCourtOfARomanHouseIsOpenToTheSky) {
  auto const house = raise_home(Game::Systems::NationID::RomanRepublic, 2);
  auto const court = LedGround::contact(house.x(), 0.0F, k_body, 2.4F);
  EXPECT_FLOAT_EQ(court.depth, 0.0F);
  EXPECT_NEAR(court.support, 0.32F, 0.02F);
  EXPECT_TRUE(LedGround::clears_buildings({house.x() + 0.1F, 0.0F, 0.0F},
                                          {house.x() - 0.1F, 0.0F, 0.0F},
                                          k_body,
                                          court.support,
                                          0.0F));
  EXPECT_GT(LedGround::contact(house.x(), -1.3F, k_body, court.support).depth, 0.0F);
  auto const wing =
      LedGround::ledge_height(house.x(), -1.3F, k_body, court.support, 4.0F);
  ASSERT_TRUE(wing);
  EXPECT_GT(*wing, 2.4F);
}

TEST_F(DrawnGroundTest, ABuildingWithAColumnTooFewIsNotLoaded) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  raise_home(Game::Systems::NationID::Carthage, 0);
  auto state = registry.capture_checkpoint();
  auto row = state.value("buildings").toArray().first().toArray();
  row.removeLast();
  state["buildings"] = QJsonArray{row};
  EXPECT_FALSE(registry.restore_checkpoint(state));
}

TEST_F(DrawnGroundTest, AFlatTenementAndAWarehouseHaveDistinctLandings) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = Game::Systems::NationID::Carthage;
  lot.visual_style = "tenement";
  registry.register_building(92U, "home", 0.0F, 0.0F, 1, 0.0F, &lot);
  auto const roof = LedGround::ledge_height(0.0F, 0.0F, k_body, 0.0F, 6.0F);
  ASSERT_TRUE(roof);
  EXPECT_GT(*roof, 2.5F);
  EXPECT_FLOAT_EQ(LedGround::contact(0.0F, 1.5F, k_body, *roof).support, *roof);

  lot.visual_style = "dock";
  registry.register_building(93U, "marketplace", 10.0F, 0.0F, 1, 0.0F, &lot);
  auto const quay = LedGround::contact(10.0F, 1.0F, k_body, 0.0F);
  EXPECT_FLOAT_EQ(quay.depth, 0.0F);
  EXPECT_FLOAT_EQ(quay.support, 0.2F);
  EXPECT_GT(LedGround::contact(10.0F, -1.0F, k_body, quay.support).depth, 0.0F);
  auto const shed = LedGround::ledge_height(10.0F, -1.0F, k_body, quay.support, 2.0F);
  ASSERT_TRUE(shed);
  EXPECT_NEAR(*shed, 2.1F, 0.01F);
}

TEST_F(DrawnGroundTest, AFarmIsOpenRowsAroundOneStore) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = Game::Systems::NationID::Carthage;
  registry.register_building(97U, "farm", 0.0F, 0.0F, 1, 0.0F, &lot);
  EXPECT_LE(LedGround::contact(-3.0F, -3.0F, k_body, 0.0F).depth, 0.0F)
      << "the rows of a field are walled off";
  EXPECT_LE(LedGround::contact(0.0F, 6.9F, k_body, 0.0F).depth, 0.0F)
      << "a knee-high boundary wall stops a man";
  EXPECT_GT(LedGround::contact(3.57F, 4.86F, k_body, 0.0F).depth, 0.0F);
  auto const store = LedGround::ledge_height(3.57F, 4.86F, k_body, 0.0F, 4.0F);
  ASSERT_TRUE(store);
  EXPECT_NEAR(*store, 2.4F, 0.05F);
}

TEST_F(DrawnGroundTest, AnArcadeIsWalkedUnderAndItsRoofWalkedOver) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = Game::Systems::NationID::Carthage;
  lot.visual_style = "portico";
  registry.register_building(98U, "marketplace", 0.0F, 0.0F, 1, 0.0F, &lot);
  auto const walk = LedGround::contact(0.0F, 1.6F, k_body, 0.0F);
  EXPECT_FLOAT_EQ(walk.depth, 0.0F) << "the columns of a portico are a wall";
  EXPECT_NEAR(walk.support, 0.16F, 0.01F);
  EXPECT_TRUE(LedGround::under_roof(0.0F, 1.6F, 0.0F));
  EXPECT_GT(LedGround::contact(0.0F, 0.6F, k_body, walk.support).depth, 0.0F)
      << "the shops behind the walk are open air";

  auto const roof = LedGround::ledge_height(0.0F, 1.6F, k_body, 0.0F, 6.0F);
  ASSERT_TRUE(roof);
  EXPECT_GT(*roof, 2.0F);
  EXPECT_FLOAT_EQ(LedGround::contact(0.0F, 1.6F, k_body, *roof).support, *roof);
  EXPECT_FALSE(LedGround::under_roof(0.0F, 1.6F, *roof));

  // A balcony storey over the walk is a floor of its own, not his ceiling.
  EXPECT_FALSE(LedGround::under_roof(0.0F, 1.6F, 2.0F));

  auto const state = registry.capture_checkpoint();
  registry.clear();
  ASSERT_TRUE(registry.restore_checkpoint(state));
  EXPECT_TRUE(LedGround::under_roof(0.0F, 1.6F, 0.0F))
      << "a loaded save walled the arcade up";
  EXPECT_FALSE(LedGround::under_roof(0.0F, 1.6F, 2.0F));
}

TEST_F(DrawnGroundTest, ClearanceIncludesBothTheTreadAndTheRider) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  Game::Systems::BuildingFootprint hall(0.0F, 0.0F, 3.0F, 3.0F, 1, 21U);
  hall.roof = {
      .eave = 3.0F, .arcade = 3.0F, .arcade_floor = 0.2F, .arcade_ceiling = 1.5F};
  registry.register_footprint(hall);
  auto const walk = LedGround::contact(0.0F, 0.0F, k_body, 0.2F);
  EXPECT_FLOAT_EQ(walk.depth, 0.0F);
  EXPECT_FLOAT_EQ(walk.support, 0.2F);
  EXPECT_GT(LedGround::contact(0.0F, 0.0F, k_body, 0.2F, 0.3F).depth, 0.0F);
  EXPECT_GT(LedGround::contact(0.0F, 1.66F, k_body, 0.61F).depth, 0.0F)
      << "a jumping shoulder passed through the lip";
  EXPECT_FLOAT_EQ(LedGround::contact(0.0F, 0.0F, k_body, 3.0F).support, 3.0F);

  registry.clear();
  hall.roof.arcade_ceiling = 1.25F;
  registry.register_footprint(hall);
  EXPECT_GT(LedGround::contact(0.0F, 0.0F, k_body, 0.0F).depth, 0.0F)
      << "the floor and ceiling leave less than a body's height";
}

TEST_F(DrawnGroundTest, ASweepUnderAnOverhangDependsOnFeetAndRiderHeight) {
  Game::Systems::BuildingFootprint lot(0.0F, 0.0F, 1.0F, 1.0F, 1, 22U);
  lot.roof.hangings[0] = {{2.0F, 0.0F, 0.02F, 0.02F}, 1.6F, 2.0F};
  Game::Systems::BuildingCollisionRegistry::instance().register_footprint(lot);
  QVector3D const from(1.0F, 0.0F, 0.0F);
  QVector3D const to(3.0F, 0.0F, 0.0F);
  EXPECT_TRUE(LedGround::clears_buildings(from, to, k_body, 0.0F, 0.0F));
  EXPECT_FALSE(LedGround::clears_buildings(from, to, k_body, 0.0F, 0.6F));
  EXPECT_TRUE(LedGround::clears_buildings(from, to, k_body, 2.0F, 0.6F));
}

TEST_F(DrawnGroundTest, ThePantheonOpensToTheSkyUnderTheOculus) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = Game::Systems::NationID::RomanRepublic;
  lot.visual_style = "pantheon";
  registry.register_building(98U, "marketplace", 0.0F, 0.0F, 1, 0.0F, &lot);
  float feet = 0.0F;
  for (int i = 94; i >= -18; --i) {
    auto const step =
        LedGround::contact(0.0F, static_cast<float>(i) * 0.1F, k_body, feet);
    ASSERT_FLOAT_EQ(step.depth, 0.0F);
    feet = step.support;
  }
  EXPECT_NEAR(feet, 0.74F, 0.02F);
  EXPECT_FALSE(LedGround::under_roof(0.0F, -1.8F, feet));
  EXPECT_TRUE(LedGround::under_roof(2.0F, -1.8F, feet));
  EXPECT_GT(LedGround::contact(2.0F, -1.8F, k_body, feet).ceiling, 10.0F);
  EXPECT_GT(LedGround::contact(0.96F, 7.36F, k_body, feet).depth, 0.0F);
  EXPECT_GT(LedGround::contact(6.5F, -1.8F, k_body, feet).depth, 0.0F);
}

TEST_F(DrawnGroundTest, TheArchVaultCurvesUpAboveTheStreet) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = Game::Systems::NationID::RomanRepublic;
  lot.visual_style = "triumphal_arch";
  registry.register_building(99U, "marketplace", 0.0F, 0.0F, 1, 0.0F, &lot);
  auto const centre = LedGround::contact(0.0F, 0.0F, k_body, 0.0F);
  auto const side = LedGround::contact(2.0F, 0.0F, k_body, 0.0F);
  EXPECT_FLOAT_EQ(centre.depth, 0.0F);
  EXPECT_FLOAT_EQ(side.depth, 0.0F);
  EXPECT_NEAR(centre.ceiling, 6.97F, 0.01F);
  EXPECT_LT(side.ceiling, centre.ceiling);
  EXPECT_GT(LedGround::contact(3.5F, 0.0F, k_body, 0.0F).depth, 0.0F);
}

TEST_F(DrawnGroundTest, ACheckpointKeepsTheHallBelowThePalaceRoof) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = Game::Systems::NationID::Carthage;
  lot.visual_style = "byrsa_palace";
  registry.register_building(97U, "marketplace", 0.0F, 0.0F, 1, 0.0F, &lot);
  auto const state = registry.capture_checkpoint();
  registry.clear();
  ASSERT_TRUE(registry.restore_checkpoint(state));

  auto const hall = LedGround::contact(0.0F, 0.0F, k_body, 1.13F);
  EXPECT_FLOAT_EQ(hall.depth, 0.0F);
  EXPECT_NEAR(hall.support, 1.13F, 0.01F);
  namespace Walk = Game::Units::LandmarkWalk;
  EXPECT_NEAR(hall.ceiling, Walk::Palace::k_nave_ceiling * Walk::k_vertical, 0.01F);
  EXPECT_FALSE(LedGround::under_roof(0.0F, Walk::Palace::k_landing + 0.5F, 0.0F));
  constexpr float top = Walk::Palace::k_pavilion_top * Walk::k_vertical;
  auto const roof = LedGround::contact(0.0F, 0.0F, k_body, top);
  EXPECT_NEAR(roof.support, top, 0.01F);
  EXPECT_FALSE(LedGround::under_roof(0.0F, 0.0F, roof.support));
}

TEST_F(DrawnGroundTest, APunicBarracksIsAKeepWithADonjonAndAGatehouse) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = Game::Systems::NationID::Carthage;
  registry.register_building(99U, "barracks", 0.0F, 0.0F, 1, 0.0F, &lot);
  auto const at = [](float x, float z) {
    return LedGround::ledge_height(x, z, k_body, 0.0F, 7.0F);
  };
  auto const keep = at(2.2F, 0.0F);
  auto const donjon = at(0.0F, -2.0F);
  auto const gatehouse = at(0.0F, 2.0F);
  auto const court = at(2.5F, 2.5F);
  ASSERT_TRUE(keep && donjon && gatehouse && court);
  EXPECT_NEAR(*keep, 3.9F, 0.01F);
  EXPECT_NEAR(*donjon, 5.56F, 0.01F);
  EXPECT_NEAR(*gatehouse, 4.48F, 0.01F);
  EXPECT_NEAR(*court, 0.44F, 0.01F);
  EXPECT_GT(LedGround::contact(2.2F, 0.0F, k_body, 0.0F).depth, 0.0F);

  // Held by the Iron Sepulcher it is one standing stone and nothing to climb.
  registry.set_barracks_guise(99U, true, 0.0F);
  EXPECT_FALSE(LedGround::ledge_height(0.0F, 0.0F, k_body, 0.0F, 7.0F));
}

TEST_F(DrawnGroundTest, AWallHoldsHimBackBelowItsCrestAndCarriesHimAboveIt) {
  namespace Walk = Game::Systems::WallWalk;
  constexpr std::uint8_t k_east_and_west = 0b1010;
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  registry.register_building(94U, "wall_segment", 0.0F, 0.0F, 1);
  registry.shape_wall(
      94U,
      {.connections = k_east_and_west, .inward = {.x = 0.0F, .z = 1.0F}, .walk = true},
      0.0F);
  auto const at = [](float across, float feet) {
    return LedGround::contact(0.0F, across, k_body, feet);
  };
  EXPECT_GT(at(0.0F, 0.0F).depth, 0.0F);
  EXPECT_GT(at(0.0F, Walk::k_deck_height).depth, 0.0F) << "there is no parapet";
  auto const crest = at(0.0F, Walk::k_crest_height);
  EXPECT_FLOAT_EQ(crest.depth, 0.0F);
  EXPECT_NEAR(crest.support, Walk::k_crest_height, 0.01F);
  auto const walk = at(Walk::k_deck_lane, Walk::k_deck_height);
  EXPECT_NEAR(walk.support, Walk::k_deck_height, 0.01F);
  // The lane under the walk is free, and he sees its boards over his head.
  auto const lane = at(Walk::k_deck_outer_edge, 0.0F);
  EXPECT_FLOAT_EQ(lane.depth, 0.0F);
  EXPECT_NEAR(lane.ceiling, Walk::k_deck_underside, 0.01F);
  EXPECT_FALSE(LedGround::ledge_height(60.0F, 0.0F, k_body, 0.0F, 8.0F));
}

TEST_F(DrawnGroundTest, AGateIsTwoTowersAndABridgeOverAnOpenRoad) {
  constexpr auto const& k_gate = Game::Systems::WallWalk::k_gatehouse;
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  registry.register_building(96U, "wall_gate", 10.0F, 0.0F, 1);
  float const tower_x = 10.0F + k_gate.tower_offset();
  // Beside the road, inside the drawn opening, there is no stone to stop him.
  float const beside_the_road = 10.0F + k_gate.passage_half - k_body - 0.02F;
  EXPECT_FLOAT_EQ(LedGround::contact(beside_the_road, 0.0F, k_body, 0.0F).depth, 0.0F);

  // The road under the bridge is open, and the towers beside it are stone.
  auto const road = LedGround::contact(10.0F, 0.0F, k_body, 0.0F);
  EXPECT_FLOAT_EQ(road.depth, 0.0F);
  EXPECT_FLOAT_EQ(road.support, LedGround::surface_height(10.0F, 0.0F));
  EXPECT_NEAR(road.ceiling, k_gate.passage_top, 0.01F);
  EXPECT_GT(LedGround::contact(tower_x, 0.0F, k_body, 0.0F).depth, 0.0F);

  // Men in ranks keep out of the same towers and have the same road.
  auto const& solid = registry.solid_bodies().boxes();
  for (float const side : {-1.0F, 1.0F}) {
    float const tower = 10.0F + (side * k_gate.tower_offset());
    for (float const face : {-k_gate.tower_half, k_gate.tower_half}) {
      EXPECT_GT(
          Game::Systems::deepest_overlap(solid, {.x = tower + (face * 0.98F)}, 0.1F),
          0.1F)
          << "tower at " << tower;
      EXPECT_FLOAT_EQ(
          Game::Systems::deepest_overlap(solid, {.x = tower + (face * 1.1F)}, 0.1F),
          0.0F)
          << "tower at " << tower;
    }
  }

  // Reaching the bridge is not enough to clear a tower. Reaching its top is.
  EXPECT_FALSE(LedGround::ledge_height(tower_x, 0.0F, k_body, 0.0F, k_gate.bridge_top));
  auto const top =
      LedGround::ledge_height(tower_x, 0.0F, k_body, 0.0F, k_gate.tower_top);
  ASSERT_TRUE(top);
  EXPECT_NEAR(*top, k_gate.tower_top, 0.01F);
  auto const bridge = LedGround::contact(10.0F, 0.0F, k_body, k_gate.bridge_top);
  EXPECT_FLOAT_EQ(bridge.depth, 0.0F);
  EXPECT_NEAR(bridge.support, k_gate.bridge_top, 0.01F);
  EXPECT_GT(LedGround::contact(tower_x, 0.0F, k_body, k_gate.bridge_top).depth, 0.0F)
      << "a tower stands above the bridge";
  // Level with the bridge it is a wall before him.
  float const before_it = k_gate.bridge_half_across + k_body - 0.1F;
  float const level_with_it = (k_gate.passage_top + k_gate.bridge_top) * 0.5F;
  EXPECT_GT(LedGround::contact(10.0F, before_it, k_body, level_with_it).depth, 0.0F);

  // A loaded save keeps the gate's heights.
  auto const state = registry.capture_checkpoint();
  registry.clear();
  ASSERT_TRUE(registry.restore_checkpoint(state));
  auto const again =
      LedGround::ledge_height(tower_x, 0.0F, k_body, 0.0F, k_gate.tower_top);
  ASSERT_TRUE(again);
  EXPECT_NEAR(*again, k_gate.tower_top, 0.01F);
}

TEST_F(DrawnGroundTest, ARomanTempleHasAPorchToStandInAndAGableToClimb) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = Game::Systems::NationID::RomanRepublic;
  registry.register_building(90U, "temple", 0.0F, 0.0F, 1, 0.0F, &lot);
  auto const podium = LedGround::ledge_height(-3.4F, 0.0F, k_body, 0.0F, 3.0F);
  ASSERT_TRUE(podium);
  EXPECT_NEAR(*podium, 1.62F, 0.03F);

  // Between the columns he is under the roof, on the podium.
  auto const porch = LedGround::contact(-2.0F, 0.0F, k_body, *podium);
  EXPECT_FLOAT_EQ(porch.depth, 0.0F);
  EXPECT_NEAR(porch.support, *podium, 0.01F);
  EXPECT_TRUE(LedGround::under_roof(-2.0F, 0.0F, *podium));
  EXPECT_GT(LedGround::contact(1.0F, 0.0F, k_body, *podium).depth, 0.0F)
      << "the cella is a closed room";

  auto const ridge = LedGround::ledge_height(1.0F, 0.0F, k_body, 0.0F, 12.0F);
  auto const eave = LedGround::ledge_height(1.0F, 2.0F, k_body, 0.0F, 12.0F);
  ASSERT_TRUE(ridge && eave);
  EXPECT_NEAR(*ridge, 9.44F, 0.05F);
  EXPECT_GT(*ridge, *eave + 0.8F) << "a gable is higher along its ridge";
  EXPECT_FALSE(LedGround::under_roof(-2.0F, 0.0F, *ridge));
}

// He used to climb it from inside, with his shield sticking out of the stone.
TEST_F(DrawnGroundTest, TheWallsBesideAPunicPorchAreSolidToTheirDrawnFace) {
  namespace Temple = Game::Visuals::Town::PunicTempleLot;
  constexpr auto scale = Game::Units::building_spawn_scale("temple");
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = Game::Systems::NationID::Carthage;
  registry.register_building(97U, "temple", 0.0F, 0.0F, 1, 0.0F, &lot);

  float const x =
      (Temple::k_porch_front + Temple::k_shrine_front) * 0.5F * scale.horizontal;
  float const face =
      (Temple::k_side_wall_z + Temple::k_side_wall_half_z) * scale.horizontal;
  float const podium = Temple::k_podium * scale.vertical;
  for (float const side : {-1.0F, 1.0F}) {
    EXPECT_FLOAT_EQ(
        LedGround::contact(x, side * (face + k_body + 0.02F), k_body, podium).depth,
        0.0F);
    EXPECT_GT(LedGround::contact(x, side * face, k_body, podium).depth, 0.0F);
    auto const top = LedGround::ledge_height(
        x, side * Temple::k_side_wall_z * scale.horizontal, 0.1F, podium, 8.0F);
    ASSERT_TRUE(top);
    EXPECT_NEAR(*top, Temple::k_side_wall_top * scale.vertical, 0.01F);
  }
  auto const porch = LedGround::ledge_height(x, 0.0F, 0.1F, podium, 8.0F);
  ASSERT_TRUE(porch);
  EXPECT_NEAR(*porch, Temple::k_porch_top * scale.vertical, 0.01F);
}

TEST_F(DrawnGroundTest, ARomanBarracksIsFourRoofsOnAPlatform) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = Game::Systems::NationID::RomanRepublic;
  registry.register_building(91U, "barracks", 0.0F, 0.0F, 1, 0.0F, &lot);
  auto const at = [](float x, float z) {
    return LedGround::ledge_height(x, z, k_body, 0.0F, 8.0F);
  };
  auto const yard = at(1.0F, 3.6F);
  auto const range = at(0.7F, -1.5F);
  auto const quarters = at(-2.7F, -0.7F);
  auto const veranda = at(0.7F, 2.4F);
  auto const tower = at(3.51F, -3.0F);
  ASSERT_TRUE(yard && range && quarters && veranda && tower);
  EXPECT_NEAR(*yard, 0.32F, 0.01F);
  EXPECT_NEAR(*range, 4.12F, 0.06F);
  EXPECT_NEAR(*quarters, 5.2F, 0.1F);
  EXPECT_GT(*veranda, 2.4F);
  EXPECT_LT(*veranda, 3.0F);
  EXPECT_NEAR(*tower, 5.72F, 0.01F);
  EXPECT_GT(LedGround::contact(0.7F, -1.5F, k_body, *yard).depth, 0.0F);
}

TEST_F(DrawnGroundTest, AMarketPitchIsBoothsOnOpenPaving) {
  namespace Stalls = Game::Visuals::Town::StallsLot;
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = Game::Systems::NationID::Carthage;
  lot.visual_style = "stalls";
  constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
  // Every way a pitch is laid out, wherever it happens to stand.
  std::set<int> seen;
  for (int step = 0; step < 80 && seen.size() < Stalls::k_variant_count; ++step) {
    float const x = -20.0F + (0.5F * static_cast<float>(step));
    int const variant = Stalls::visual_variant(x, 0.0F);
    if (!seen.insert(variant).second) {
      continue;
    }
    registry.clear();
    registry.register_building(92U, "marketplace", x, 0.0F, 1, 0.0F, &lot);
    float const pad = Stalls::k_ground * scale.vertical;
    auto const corner = LedGround::contact(
        x + (1.2F * scale.horizontal), 1.2F * scale.horizontal, k_body, 0.0F);
    EXPECT_FLOAT_EQ(corner.depth, 0.0F) << "the open of a pitch is walled off";
    EXPECT_NEAR(corner.support, pad, 0.01F);
    auto const& pitch = Stalls::k_pitches[static_cast<std::size_t>(variant)];
    for (int index = 0; index < pitch.booths; ++index) {
      auto const& booth = pitch.booth[static_cast<std::size_t>(index)];
      float const bx = x + (booth.x * scale.horizontal);
      float const bz = booth.z * scale.horizontal;
      EXPECT_GT(LedGround::contact(bx, bz, k_body, pad).depth, 0.0F)
          << "he walked through a booth of layout " << variant;
      auto const cloth = LedGround::ledge_height(bx, bz, k_body, pad, 3.0F);
      ASSERT_TRUE(cloth);
      EXPECT_NEAR(*cloth, Stalls::k_ridge * scale.vertical, 0.08F)
          << "the tent of a booth is climbed to its ridge";
    }
  }
  EXPECT_EQ(seen.size(), static_cast<std::size_t>(Stalls::k_variant_count));
}

TEST_F(DrawnGroundTest, AFountainIsABasinRoundItsBowl) {
  namespace Fountain = Game::Visuals::Town::FountainLot;
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = Game::Systems::NationID::Carthage;
  lot.visual_style = "fountain";
  registry.register_building(92U, "marketplace", 0.0F, 0.0F, 1, 0.0F, &lot);
  constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
  float const steps = Fountain::k_step_top * scale.vertical;
  float const rim = Fountain::k_basin_top * scale.vertical;
  auto const walk = LedGround::contact(
      (Fountain::k_basin_half + 0.2F) * scale.horizontal, 0.0F, 0.1F, 0.0F);
  EXPECT_FLOAT_EQ(walk.depth, 0.0F) << "the steps of a fountain are a wall";
  EXPECT_NEAR(walk.support, steps, 0.01F);
  // He stands in the basin, and the bowl over it is out of his reach.
  auto const wade = LedGround::contact(
      (Fountain::k_basin_half - 0.2F) * scale.horizontal, 0.0F, 0.1F, rim);
  EXPECT_FLOAT_EQ(wade.depth, 0.0F);
  EXPECT_NEAR(wade.support, rim, 0.01F);
  EXPECT_GT(LedGround::contact(0.0F, 0.0F, k_body, rim).depth, 0.0F);
  auto const bowl = LedGround::ledge_height(0.0F, 0.0F, k_body, rim, 3.0F);
  ASSERT_TRUE(bowl);
  EXPECT_NEAR(*bowl, Fountain::k_bowl_top * scale.vertical, 0.01F);
}

TEST_F(DrawnGroundTest, AStableIsAYardBeforeItsStalls) {
  namespace Stable = Game::Visuals::Town::StableLot;
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
  Engine::Core::BuildingComponent lot;
  lot.visual_style = "stable";
  for (auto const nation :
       {Game::Systems::NationID::RomanRepublic, Game::Systems::NationID::Carthage}) {
    registry.clear();
    lot.original_nation_id = nation;
    registry.register_building(92U, "marketplace", 0.0F, 0.0F, 1, 0.0F, &lot);
    for (auto const& stand : Stable::k_stands) {
      auto const yard = LedGround::contact(
          stand.x * scale.horizontal, stand.z * scale.horizontal, k_body, 0.0F);
      EXPECT_FLOAT_EQ(yard.depth, 0.0F) << "a horse stands in a wall";
      EXPECT_NEAR(yard.support, Stable::k_yard * scale.vertical, 0.01F);
    }
    float const stalls = Stable::k_stalls.z * scale.horizontal;
    EXPECT_GT(LedGround::contact(0.0F, stalls, k_body, 0.0F).depth, 0.0F);
    auto const roof = LedGround::ledge_height(0.0F, stalls, k_body, 0.0F, 4.0F);
    ASSERT_TRUE(roof);
    float const top = nation == Game::Systems::NationID::Carthage
                          ? Stable::k_stalls.top
                          : Stable::k_stalls.top + Stable::k_stalls.rise;
    EXPECT_NEAR(*roof, top * scale.vertical, 0.12F);
  }
}

TEST_F(DrawnGroundTest, ACampIsOpenGroundBetweenItsTents) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = Game::Systems::NationID::Carthage;
  registry.register_building(92U, "mercenary_camp", 0.0F, 0.0F, 1, 0.0F, &lot);
  EXPECT_FLOAT_EQ(LedGround::contact(0.0F, 0.35F, k_body, 0.0F).depth, 0.0F)
      << "the fire at the heart of a camp is walled off";
  EXPECT_GT(LedGround::contact(0.0F, -2.45F, k_body, 0.0F).depth, 0.0F);
  auto const pavilion = LedGround::ledge_height(0.0F, -2.45F, k_body, 0.0F, 4.0F);
  ASSERT_TRUE(pavilion);
  EXPECT_NEAR(*pavilion, 2.55F, 0.05F);

  registry.clear();
  lot.original_nation_id = Game::Systems::NationID::RomanRepublic;
  registry.register_building(93U, "castra", 0.0F, 0.0F, 1, 0.0F, &lot);
  EXPECT_FLOAT_EQ(LedGround::contact(0.0F, 3.6F, k_body, 0.0F).depth, 0.0F)
      << "the gate of a castra is shut to its own commander";
  EXPECT_GT(LedGround::contact(-3.4F, 0.0F, k_body, 0.0F).depth, 0.0F)
      << "a palisade is no obstacle";
  EXPECT_FLOAT_EQ(LedGround::contact(-1.0F, 1.0F, k_body, 0.0F).depth, 0.0F);
}
