#include <QVector3D>

#include <gtest/gtest.h>

#include "game/map/map_definition.h"
#include "game/map/terrain.h"
#include "game/map/terrain_service.h"
#include "render/entity/ambient_people.h"
#include "render/entity/ambient_visibility.h"

namespace {

TEST(AmbientVisibilityTest, FadesBeforeDistanceAndPixelCutoffs) {
  using Render::GL::ambient_visibility;
  EXPECT_FLOAT_EQ(ambient_visibility(0.0F, 100.0F, -1.0F, 20.0F), 1.0F);
  EXPECT_FLOAT_EQ(ambient_visibility(6400.0F, 100.0F), 1.0F);
  EXPECT_NEAR(ambient_visibility(8200.0F, 100.0F), 0.5F, 1e-5F);
  EXPECT_FLOAT_EQ(ambient_visibility(10000.0F, 100.0F), 0.0F);
  EXPECT_FLOAT_EQ(ambient_visibility(0.0F, 100.0F, 20.0F, 20.0F), 0.0F);
  EXPECT_NEAR(ambient_visibility(0.0F, 100.0F, 23.5F, 20.0F), 0.5F, 1e-5F);
  EXPECT_FLOAT_EQ(ambient_visibility(0.0F, 100.0F, 27.0F, 20.0F), 1.0F);
}

constexpr float k_hill_radius = 12.0F;
constexpr float k_hill_height = 3.0F;

class AmbientPeopleGroundingTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Map::MapDefinition map;
    map.grid.width = 48;
    map.grid.height = 48;
    map.grid.tile_size = 1.0F;
    map.coordSystem = Game::Map::CoordSystem::World;
    map.biome.procedural_boulders_enabled = false;
    map.biome.procedural_iron_ore_enabled = false;
    map.biome.procedural_trees_enabled = false;
    map.biome.ground_irregularity_enabled = false;
    map.biome.irregularity_amplitude = 0.0F;
    Game::Map::TerrainFeature hill;
    hill.type = Game::Map::TerrainType::Hill;
    hill.center_x = 0.0F;
    hill.center_z = 0.0F;
    hill.radius = k_hill_radius;
    hill.height = k_hill_height;
    hill.exact_height = true;
    hill.shape = Game::Map::HillShape::Blob;
    hill.entrances.emplace_back(k_hill_radius + 2.0F, 0.0F, 0.0F);
    map.terrain = {hill};
    Game::Map::TerrainService::instance().initialize(map);
  }

  void TearDown() override { Game::Map::TerrainService::instance().clear(); }

  static auto terrain() -> const Game::Map::TerrainService& {
    return Game::Map::TerrainService::instance();
  }

  static auto height_at(float x, float z) -> float {
    return terrain().resolve_surface_world_y(x, z, 0.0F, 0.0F);
  }
};

// A building on the hill's flank, unrotated, at the terrain height under its
// centre - where the game seats every building.
constexpr float k_building_x = -10.0F;
constexpr float k_building_z = 0.0F;

auto footing() -> Render::GL::AmbientFooting {
  return {.known = true,
          .center_x = 0.0F,
          .center_z = 0.0F,
          .half_width = 1.5F,
          .half_depth = 1.5F};
}

TEST_F(AmbientPeopleGroundingTest, ResidentsFollowTheStreetInBothDirections) {
  const float seat = height_at(k_building_x, k_building_z);
  for (const float dx : {-3.0F, 3.0F}) {
    const QVector3D point(k_building_x + dx, seat + 0.22F, k_building_z);
    EXPECT_FLOAT_EQ(Render::GL::doorstep_ground_height(&terrain(), point, seat, 3.0F),
                    height_at(point.x(), point.z()));
  }
}

TEST_F(AmbientPeopleGroundingTest, ThresholdLiftEndsWithinOneStep) {
  const float seat = height_at(k_building_x, k_building_z);
  const QVector3D point(k_building_x, seat + 0.22F, k_building_z);
  EXPECT_NEAR(Render::GL::doorstep_ground_height(&terrain(), point, seat, 0.0F),
              point.y(),
              1e-5F);
  EXPECT_FLOAT_EQ(Render::GL::doorstep_ground_height(&terrain(), point, seat, 0.5F),
                  seat);
  EXPECT_FLOAT_EQ(Render::GL::doorstep_ground_height(nullptr, point, seat, 1.0F), seat);
}

TEST_F(AmbientPeopleGroundingTest, AVillagerUphillOfTheBuildingStandsOnTheSlope) {
  const float seat = height_at(k_building_x, k_building_z);
  const QVector3D local(3.0F, 0.0F, 0.0F);
  const QVector3D on_plane(k_building_x + local.x(), seat, k_building_z);
  const float ground = height_at(on_plane.x(), on_plane.z());
  ASSERT_GT(ground, seat + 0.2F) << "the test needs a real slope beside the building";

  const float feet =
      Render::GL::ambient_ground_height(&terrain(), footing(), local, on_plane);
  EXPECT_NEAR(feet, ground, 1.0e-4F)
      << "a villager placed on the building's plane would stand " << ground - seat
      << " m inside the hillside";
}

TEST_F(AmbientPeopleGroundingTest, AVillagerDownhillOfTheBuildingDoesNotHangInTheAir) {
  const float seat = height_at(k_building_x, k_building_z);
  const QVector3D local(-3.0F, 0.0F, 0.0F);
  const QVector3D on_plane(k_building_x + local.x(), seat, k_building_z);
  const float ground = height_at(on_plane.x(), on_plane.z());
  ASSERT_LT(ground, seat - 0.2F);

  EXPECT_NEAR(Render::GL::ambient_ground_height(&terrain(), footing(), local, on_plane),
              ground,
              1.0e-4F);
}

TEST_F(AmbientPeopleGroundingTest, OnTheFootingAVillagerStandsOnTheFloor) {
  const float seat = height_at(k_building_x, k_building_z);
  const QVector3D local(-1.2F, 0.0F, 0.0F);
  const QVector3D on_plane(k_building_x + local.x(), seat, k_building_z);
  ASSERT_LT(height_at(on_plane.x(), on_plane.z()), seat);

  EXPECT_NEAR(Render::GL::ambient_ground_height(&terrain(), footing(), local, on_plane),
              seat,
              1.0e-4F)
      << "the building floor holds the villager up where the ground falls away";
}

TEST_F(AmbientPeopleGroundingTest, WithoutTerrainTheBuildingPlaneIsTheGround) {
  const QVector3D on_plane(2.0F, 1.25F, 3.0F);
  EXPECT_FLOAT_EQ(Render::GL::ambient_ground_height(
                      nullptr, footing(), QVector3D(4.0F, 0.0F, 0.0F), on_plane),
                  1.25F);
}

} // namespace
