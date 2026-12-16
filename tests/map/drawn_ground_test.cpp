#include <QVector3D>

#include <gtest/gtest.h>
#include <vector>

#include "game/map/map_definition.h"
#include "game/map/shoreline.h"
#include "game/map/terrain.h"
#include "game/map/terrain_service.h"
#include "game/systems/navigation/led_ground.h"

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
  void TearDown() override { Game::Map::TerrainService::instance().clear(); }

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

TEST_F(DrawnGroundTest, TheGapBetweenTwoTreesIsOpenAndTheirTrunksAreNot) {
  lay_out({prop_at(WorldProp::Type::PineTree, -0.7F, 1.0F),
           prop_at(WorldProp::Type::PineTree, 0.7F, 1.0F)});
  EXPECT_LE(LedGround::contact(0.0F, 0.0F, k_body, 0.0F).depth, 0.0F);
  EXPECT_GT(LedGround::contact(0.7F, 0.0F, k_body, 0.0F).depth, 0.0F);
  EXPECT_GT(LedGround::contact(0.7F, 0.0F, k_body, 1.5F).depth, 0.0F)
      << "a tree is not something he jumps over";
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
