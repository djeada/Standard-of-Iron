#include <QJsonArray>
#include <QJsonObject>
#include <QVector3D>

#include <gtest/gtest.h>
#include <vector>

#include "game/core/component_structures.h"
#include "game/map/map_definition.h"
#include "game/map/shoreline.h"
#include "game/map/terrain.h"
#include "game/map/terrain_service.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/nation_id.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/nav_grid.h"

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

  EXPECT_LT(Game::Map::water_reach(terrain, k_clear_of_the_bridge, bank - 0.3F), 0.0F)
      << "the dry bank counts as water";
  EXPECT_GT(Game::Map::water_reach(terrain, k_clear_of_the_bridge, bank + 0.3F), 0.0F);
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
  auto const ridge = LedGround::ledge_height(0.0F, 2.0F, k_body, 0.0F, 3.0F);
  ASSERT_TRUE(ridge);
  EXPECT_NEAR(*ridge, 2.445F, 0.01F);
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

TEST_F(DrawnGroundTest, AnOldReplayWithoutRoofGeometryKeepsASolidFacade) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  registry.register_building(91U, "home", 0.0F, 2.0F, 1, 90.0F);
  auto state = registry.capture_checkpoint();
  auto row = state.value("buildings").toArray().first().toArray();
  while (row.size() > 15) {
    row.removeLast();
  }
  state["buildings"] = QJsonArray{row};
  ASSERT_TRUE(registry.restore_checkpoint(state));
  EXPECT_GT(LedGround::contact(1.0F, 2.0F, k_body, 0.0F).depth, 0.0F);
  EXPECT_FALSE(LedGround::ledge_height(1.0F, 2.0F, k_body, 0.0F, 6.0F));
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
  EXPECT_FLOAT_EQ(quay.support, 0.15F);
  EXPECT_GT(LedGround::contact(10.0F, -1.0F, k_body, quay.support).depth, 0.0F);
  auto const shed = LedGround::ledge_height(10.0F, -1.0F, k_body, quay.support, 2.0F);
  ASSERT_TRUE(shed);
  EXPECT_NEAR(*shed, 1.575F, 0.01F);
}

TEST_F(DrawnGroundTest, CrestingOneWallCannotIgnoreItsNeighborOrGateTower) {
  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  registry.register_building(94U, "wall_segment", 0.0F, 0.0F, 1);
  registry.register_building(95U, "wall_segment", 2.0F, 0.0F, 1);
  registry.register_building(96U, "wall_gate", 10.0F, 0.0F, 1);
  EXPECT_GT(LedGround::contact(0.0F, 0.0F, k_body, 4.0F).depth, 0.0F);
  EXPECT_FLOAT_EQ(LedGround::contact(0.0F, 0.0F, k_body, 4.0F, 94U).depth, 0.0F);
  EXPECT_GT(LedGround::contact(2.0F, 0.0F, k_body, 4.0F, 94U).depth, 0.0F);
  EXPECT_FALSE(LedGround::ledge_height(13.5F, 0.0F, k_body, 0.0F, 8.0F, 96U));
  EXPECT_FALSE(LedGround::ledge_height(60.0F, 0.0F, k_body, 0.0F, 8.0F));
}
