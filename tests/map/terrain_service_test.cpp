#include <algorithm>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <utility>
#include <vector>

#include "app/session/skirmish_loader.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/map_transformer.h"
#include "game/map/procedural_tree_generation.h"
#include "game/map/scatter/spawn_validator.h"
#include "game/map/terrain_service.h"
#include "game/systems/default_content.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "render/scene/scene_renderer.h"
#include "scene/camera.h"

namespace {

class TerrainServiceTest : public ::testing::Test {
protected:
  void TearDown() override {
    Game::Map::MapTransformer::setFactoryRegistry(nullptr);
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
  }
};

auto runtime_tree_count(const Game::Map::TerrainService& terrain) -> std::size_t {
  return static_cast<std::size_t>(std::count_if(
      terrain.world_props().begin(), terrain.world_props().end(), [](const auto& prop) {
        return !prop.persistent && Game::Map::is_tree_world_prop_type(prop.type);
      }));
}

auto runtime_trees_respect_road_clearance(const Game::Map::TerrainService& terrain,
                                          float clearance) -> bool {
  return std::none_of(
      terrain.world_props().begin(),
      terrain.world_props().end(),
      [&](const auto& prop) {
        if (prop.persistent || !Game::Map::is_tree_world_prop_type(prop.type)) {
          return false;
        }
        QVector3D const world_pos = terrain.world_prop_world_position(prop);
        return terrain.is_point_near_road(world_pos.x(), world_pos.z(), clearance);
      });
}

auto brute_point_near_road(const std::vector<Game::Map::RoadSegment>& roads,
                           float world_x,
                           float world_z,
                           float clearance) -> bool {
  for (const auto& road : roads) {
    const float radius = std::max(0.0F, road.width * 0.5F + std::max(clearance, 0.0F));
    const float dx = road.end.x() - road.start.x();
    const float dz = road.end.z() - road.start.z();
    const float length_sq = dx * dx + dz * dz;
    float closest_x = road.start.x();
    float closest_z = road.start.z();
    if (length_sq >= 0.0001F) {
      const float px = world_x - road.start.x();
      const float pz = world_z - road.start.z();
      const float t = std::clamp((px * dx + pz * dz) / length_sq, 0.0F, 1.0F);
      closest_x += t * dx;
      closest_z += t * dz;
    }
    const float point_dx = world_x - closest_x;
    const float point_dz = world_z - closest_z;
    if (point_dx * point_dx + point_dz * point_dz <= radius * radius) {
      return true;
    }
  }
  return false;
}

TEST_F(TerrainServiceTest, AMapNumbersItsPropsTheSameWhateverWasLoadedBefore) {

  const auto map_with_props = [](int count) {
    Game::Map::MapDefinition map_def;
    map_def.grid.width = 24;
    map_def.grid.height = 24;
    map_def.grid.tile_size = 1.0F;
    map_def.biome.procedural_boulders_enabled = false;
    map_def.biome.procedural_iron_ore_enabled = false;
    map_def.biome.procedural_trees_enabled = false;
    for (int index = 0; index < count; ++index) {
      Game::Map::WorldProp prop;
      prop.type = Game::Map::WorldProp::Type::Boulder;
      prop.x = 4.0F + (static_cast<float>(index) * 2.0F);
      prop.z = 6.0F;
      map_def.world_props.push_back(prop);
    }
    return map_def;
  };
  const auto authored_ids = [](const Game::Map::TerrainService& terrain) {
    std::vector<std::uint64_t> ids;
    for (const auto& prop : terrain.authored_world_props()) {
      ids.push_back(prop.id);
    }
    return ids;
  };

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_with_props(3));
  const auto first_load = authored_ids(terrain);
  ASSERT_EQ(first_load.size(), 3U);

  terrain.initialize(map_with_props(10));
  terrain.initialize(map_with_props(3));
  const auto second_load = authored_ids(terrain);
  EXPECT_EQ(second_load, first_load)
      << "the same map numbered its props differently after another map was loaded";
}

TEST_F(TerrainServiceTest, ArenaAudienceBelongsToTheMapAndItsRenderSnapshot) {
  Game::Map::MapDefinition map;
  map.grid.width = map.grid.height = 9;
  map.arena_games = true;
  Game::Map::TerrainService terrain;
  terrain.initialize(map);
  const auto snapshot = terrain.clone();
  terrain.clear();
  EXPECT_FALSE(terrain.arena_games());
  EXPECT_TRUE(snapshot->arena_games());
  map.arena_games = false;
  terrain.initialize(map);
  EXPECT_FALSE(terrain.arena_games());
}

TEST_F(TerrainServiceTest, BuildsDerivedFieldForFlatTerrainWithIrregularity) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 6;
  map_def.grid.height = 5;
  map_def.grid.tile_size = 1.5F;

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);

  const auto& field = terrain.terrain_field();

  ASSERT_FALSE(field.empty());
  EXPECT_EQ(field.width, 6);
  EXPECT_EQ(field.height, 5);
  EXPECT_FLOAT_EQ(field.tile_size, 1.5F);
  EXPECT_EQ(field.heights.size(), 30U);
  EXPECT_EQ(field.slopes.size(), 30U);
  EXPECT_EQ(field.curvature.size(), 30U);
  EXPECT_TRUE(std::any_of(field.heights.begin(), field.heights.end(), [](float height) {
    return height > 0.005F;
  }));
  EXPECT_TRUE(std::any_of(field.slopes.begin(), field.slopes.end(), [](float slope) {
    return slope > 0.000001F;
  }));
  EXPECT_TRUE(
      std::any_of(field.curvature.begin(), field.curvature.end(), [](float curvature) {
        return std::abs(curvature) > 0.0001F;
      }));
}

TEST_F(TerrainServiceTest, BattlefieldReliefIsBroadAndGameplayAuthoritative) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 80;
  map_def.grid.height = 80;
  map_def.grid.tile_size = 1.0F;
  map_def.biome.seed = 9917U;
  map_def.biome.ground_irregularity_enabled = true;
  map_def.biome.irregularity_scale = 0.12F;
  map_def.biome.irregularity_amplitude = 0.10F;

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);

  const auto* height_map = terrain.get_height_map();
  ASSERT_NE(height_map, nullptr);
  const auto& heights = height_map->get_height_data();
  const auto [minimum, maximum] = std::minmax_element(heights.begin(), heights.end());
  ASSERT_NE(minimum, heights.end());
  EXPECT_GT(*maximum - *minimum, 0.25F);

  float greatest_neighbor_step = 0.0F;
  for (int z = 1; z < map_def.grid.height; ++z) {
    for (int x = 1; x < map_def.grid.width; ++x) {
      const float center = height_map->get_height_at_grid(x, z);
      greatest_neighbor_step =
          std::max(greatest_neighbor_step,
                   std::abs(center - height_map->get_height_at_grid(x - 1, z)));
      greatest_neighbor_step =
          std::max(greatest_neighbor_step,
                   std::abs(center - height_map->get_height_at_grid(x, z - 1)));
    }
  }
  EXPECT_LT(greatest_neighbor_step, 0.25F);
}

TEST_F(TerrainServiceTest, DerivedFieldCapturesSlopeAndCurvature) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 16;
  map_def.grid.height = 16;
  map_def.grid.tile_size = 1.0F;
  map_def.terrain.push_back(
      {Game::Map::TerrainType::Hill, 0.0F, 0.0F, 4.0F, 8.0F, 8.0F, 3.0F});

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);

  const auto& field = terrain.terrain_field();

  ASSERT_FALSE(field.empty());
  EXPECT_TRUE(std::any_of(field.slopes.begin(), field.slopes.end(), [](float slope) {
    return slope > 0.05F;
  }));
  EXPECT_TRUE(std::any_of(field.curvature.begin(),
                          field.curvature.end(),
                          [](float curvature) { return std::abs(curvature) > 0.01F; }));
}

TEST_F(TerrainServiceTest, TreeLookupConvertsGridAuthoredPropsToWorldCoordinates) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 32;
  map_def.grid.height = 32;
  map_def.grid.tile_size = 1.0F;
  Game::Map::apply_ground_type_defaults(map_def.biome,
                                        Game::Map::GroundType::SoilRocky);
  map_def.world_props.push_back(
      {.type = Game::Map::WorldProp::Type::PineTree, .x = 3.0F, .z = 4.0F});

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);

  auto const tree = terrain.find_tree_near_world(-12.5F, -11.5F, 0.75F);
  ASSERT_TRUE(tree.has_value());
  EXPECT_NEAR(tree->x, -12.5F, 0.0001F);
  EXPECT_NEAR(tree->z, -11.5F, 0.0001F);
}

TEST_F(TerrainServiceTest, SmallMapsDoNotGenerateRuntimeHarvestScatter) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 16;
  map_def.grid.height = 16;
  map_def.grid.tile_size = 1.0F;
  map_def.biome.seed = 42U;
  Game::Map::apply_ground_type_defaults(map_def.biome,
                                        Game::Map::GroundType::SoilRocky);

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);

  EXPECT_TRUE(terrain.world_props().empty());
  EXPECT_TRUE(terrain.authored_world_props().empty());
}

TEST_F(TerrainServiceTest, LargeMapsGenerateRuntimeHarvestScatterOnce) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 96;
  map_def.grid.height = 96;
  map_def.grid.tile_size = 1.0F;
  map_def.biome.seed = 42U;
  Game::Map::apply_ground_type_defaults(map_def.biome,
                                        Game::Map::GroundType::SoilRocky);

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);

  EXPECT_TRUE(terrain.authored_world_props().empty());
  EXPECT_FALSE(terrain.world_props().empty());
  EXPECT_TRUE(std::any_of(terrain.world_props().begin(),
                          terrain.world_props().end(),
                          [](const Game::Map::WorldProp& prop) {
                            return !prop.persistent &&
                                   Game::Map::is_harvestable_world_prop_type(prop.type);
                          }));
}

TEST_F(TerrainServiceTest, GeneratedRuntimeTreesAvoidRoadClearanceOnInitialize) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 96;
  map_def.grid.height = 96;
  map_def.grid.tile_size = 1.0F;
  map_def.biome.seed = 4242U;
  Game::Map::apply_ground_type_defaults(map_def.biome, Game::Map::GroundType::GrassDry);
  map_def.roads.push_back(
      {QVector3D(-40.0F, 0.0F, 0.0F), QVector3D(40.0F, 0.0F, 0.0F), 4.0F});

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);

  float const clearance = Render::Ground::make_tree_spawn_config().road_clearance;
  EXPECT_GT(runtime_tree_count(terrain), 0U);
  EXPECT_TRUE(runtime_trees_respect_road_clearance(terrain, clearance));
}

TEST_F(TerrainServiceTest, AFieldsFlatKeepsGeneratedScatterOffItsLevelGround) {
  auto build = [](bool fields) {
    Game::Map::MapDefinition map_def;
    map_def.grid.width = 96;
    map_def.grid.height = 96;
    map_def.grid.tile_size = 1.0F;
    map_def.biome.seed = 42U;
    Game::Map::apply_ground_type_defaults(map_def.biome,
                                          Game::Map::GroundType::ForestMud);
    Game::Map::TerrainFeature flat;
    flat.type = Game::Map::TerrainType::Flat;
    flat.width = 50.0F;
    flat.depth = 34.0F;
    flat.rotation_deg = 90.0F;
    flat.fields = fields;
    map_def.terrain.push_back(flat);
    return map_def;
  };
  auto inside_level_core = [](const Game::Map::TerrainService& terrain) {
    int count = 0;
    for (const auto& prop : terrain.world_props()) {
      const auto [x, z] = terrain.world_prop_world_xz(prop);
      const float nx = x / (17.0F * 0.8F);
      const float nz = z / (25.0F * 0.8F);
      if (!prop.persistent && (nx * nx) + (nz * nz) <= 1.0F) {
        ++count;
      }
    }
    return count;
  };

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(build(false));
  ASSERT_GT(inside_level_core(terrain), 0)
      << "the wet pine biome must scatter into an ordinary clearing, or this proves "
         "nothing";
  const std::size_t trees_elsewhere = runtime_tree_count(terrain);

  terrain.initialize(build(true));
  EXPECT_EQ(inside_level_core(terrain), 0)
      << "a flat authored as fields is where a player lays farms; a pine or boulder "
         "scattered onto it refuses the plot";
  EXPECT_GT(runtime_tree_count(terrain), 0U);
  EXPECT_LT(runtime_tree_count(terrain), trees_elsewhere);
}

TEST_F(TerrainServiceTest, FieldsInsideAWoodAreAClearingNotForestGround) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 96;
  map_def.grid.height = 96;
  map_def.grid.tile_size = 1.0F;
  map_def.biome.procedural_trees_enabled = false;
  map_def.biome.procedural_boulders_enabled = false;
  map_def.biome.procedural_iron_ore_enabled = false;
  Game::Map::TerrainFeature flat;
  flat.type = Game::Map::TerrainType::Flat;
  flat.width = 30.0F;
  flat.depth = 30.0F;
  flat.fields = true;
  map_def.terrain.push_back(flat);
  Game::Map::TerrainFeature wood;
  wood.type = Game::Map::TerrainType::Forest;
  wood.radius = 30.0F;
  map_def.terrain.push_back(wood);

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);
  const auto* height_map = terrain.get_height_map();
  ASSERT_NE(height_map, nullptr);

  constexpr int k_centre = 48;
  EXPECT_TRUE(height_map->is_fields(k_centre, k_centre));
  EXPECT_EQ(height_map->getTerrainType(k_centre, k_centre),
            Game::Map::TerrainType::Flat)
      << "a wood painted over a clearing must not turn the tilled ground back into "
         "forest, or cavalry is refused a field with no tree on it";
  EXPECT_FALSE(height_map->is_fields(k_centre + 25, k_centre));
  EXPECT_EQ(height_map->getTerrainType(k_centre + 25, k_centre),
            Game::Map::TerrainType::Forest)
      << "the wood round the clearing stays a wood";
}

TEST_F(TerrainServiceTest, HillEntrancesCarveLowerCenterPathThanShoulders) {
  Game::Map::TerrainHeightMap height_map(41, 41, 1.0F);
  Game::Map::TerrainFeature hill{
      .type = Game::Map::TerrainType::Hill,
      .center_x = 0.0F,
      .center_z = 0.0F,
      .width = 14.0F,
      .depth = 14.0F,
      .height = 5.0F,
  };
  hill.entrances.emplace_back(0.0F, 0.0F, -7.0F);

  height_map.build_from_features({hill});

  constexpr int k_center_x = 20;
  EXPECT_TRUE(height_map.isHillEntrance(k_center_x, 15));
  EXPECT_TRUE(height_map.is_walkable(k_center_x, 15));
  EXPECT_TRUE(height_map.is_walkable(k_center_x, 16));
  EXPECT_LT(height_map.get_height_at_grid(k_center_x, 15),
            height_map.get_height_at_grid(k_center_x - 2, 15));
  EXPECT_LT(height_map.get_height_at_grid(k_center_x, 16),
            height_map.get_height_at_grid(k_center_x - 2, 16));
  EXPECT_LT(height_map.get_height_at_grid(k_center_x, 14),
            height_map.get_height_at_grid(k_center_x, 15));
  EXPECT_LT(height_map.get_height_at_grid(k_center_x, 15),
            height_map.get_height_at_grid(k_center_x, 16));
}

TEST_F(TerrainServiceTest, HillWithoutAuthoredEntranceGetsDeterministicAccess) {
  Game::Map::TerrainHeightMap height_map(41, 41, 1.0F);
  const Game::Map::TerrainFeature hill{
      .type = Game::Map::TerrainType::Hill,
      .center_x = 0.0F,
      .center_z = 0.0F,
      .width = 18.0F,
      .depth = 14.0F,
      .height = 5.0F,
  };

  height_map.build_from_features({hill});

  int entrance_cells = 0;
  for (int z = 0; z < height_map.get_height(); ++z) {
    for (int x = 0; x < height_map.get_width(); ++x) {
      entrance_cells += height_map.isHillEntrance(x, z) ? 1 : 0;
    }
  }

  EXPECT_GT(entrance_cells, 0);
  EXPECT_TRUE(height_map.is_walkable(20, 20));
}

TEST_F(TerrainServiceTest, HillEntranceApronBridgesAuthoredPointToIrregularFoot) {
  Game::Map::TerrainHeightMap height_map(61, 61, 1.0F);
  Game::Map::TerrainFeature hill{
      .type = Game::Map::TerrainType::Hill,
      .center_x = 0.0F,
      .center_z = 0.0F,
      .width = 20.0F,
      .depth = 18.0F,
      .height = 5.0F,
      .rotation_deg = 27.0F,
  };
  hill.entrances.emplace_back(-14.0F, 0.0F, 0.0F);

  height_map.build_from_features({hill});

  float previous_height = height_map.get_height_at_grid(4, 30);
  for (int x = 4; x <= 30; ++x) {
    EXPECT_TRUE(height_map.isHillEntrance(x, 30)) << "x=" << x;
    EXPECT_TRUE(height_map.is_walkable(x, 30)) << "x=" << x;
    const float height = height_map.get_height_at_grid(x, 30);
    EXPECT_GE(height + 0.08F, previous_height) << "x=" << x;
    EXPECT_LT(std::abs(height - previous_height), 0.75F) << "x=" << x;
    previous_height = height;
  }
  EXPECT_GT(height_map.get_height_at_grid(17, 30), 0.0F);
  EXPECT_LT(height_map.get_height_at_grid(17, 30),
            height_map.get_height_at_grid(20, 30));
  EXPECT_LT(height_map.get_height_at_grid(20, 30),
            height_map.get_height_at_grid(23, 30));
}

TEST_F(TerrainServiceTest, ForestAndRiverAreaFeaturesKeepTheirRuntimeTypes) {
  Game::Map::TerrainHeightMap height_map(21, 21, 1.0F);
  const Game::Map::TerrainFeature forest{
      .type = Game::Map::TerrainType::Forest,
      .center_x = -5.0F,
      .center_z = 0.0F,
      .width = 8.0F,
      .depth = 10.0F,
  };
  const Game::Map::TerrainFeature river{
      .type = Game::Map::TerrainType::River,
      .center_x = 5.0F,
      .center_z = 0.0F,
      .width = 8.0F,
      .depth = 10.0F,
  };

  height_map.build_from_features({forest, river});

  EXPECT_EQ(height_map.getTerrainType(5, 10), Game::Map::TerrainType::Forest);
  EXPECT_EQ(height_map.getTerrainType(15, 10), Game::Map::TerrainType::River);
  EXPECT_FLOAT_EQ(height_map.get_height_at_grid(5, 10), 0.0F);
  EXPECT_FLOAT_EQ(height_map.get_height_at_grid(15, 10), 0.0F);
  EXPECT_TRUE(height_map.is_walkable(5, 10));
  EXPECT_FALSE(height_map.is_walkable(15, 10));
}

TEST_F(TerrainServiceTest, RiverProfileIsFlatAndCarvesThroughMountain) {
  Game::Map::TerrainHeightMap height_map(41, 41, 1.0F);
  const Game::Map::TerrainFeature mountain{
      .type = Game::Map::TerrainType::Mountain,
      .center_x = 0.0F,
      .center_z = 0.0F,
      .radius = 10.0F,
      .height = 8.0F,
  };
  height_map.build_from_features({mountain});

  const float original_shoulder_height = height_map.get_height_at(0.0F, 4.0F);
  ASSERT_GT(original_shoulder_height, 0.1F);

  Game::Map::RiverSegment first{
      .start = QVector3D(-15.0F, 0.0F, 0.0F),
      .end = QVector3D(0.0F, 0.0F, 0.0F),
      .width = 4.0F,
  };
  Game::Map::RiverSegment second{
      .start = QVector3D(0.0F, 0.0F, 0.0F),
      .end = QVector3D(15.0F, 0.0F, 0.0F),
      .width = 4.0F,
  };
  height_map.add_river_segments({first, second});

  const auto& runtime_rivers = height_map.get_river_segments();
  ASSERT_EQ(runtime_rivers.size(), 2U);
  EXPECT_FLOAT_EQ(runtime_rivers[0].end.y(), runtime_rivers[1].start.y());
  EXPECT_FLOAT_EQ(runtime_rivers[0].start.y(), runtime_rivers[0].end.y());
  EXPECT_FLOAT_EQ(runtime_rivers[0].end.y(), runtime_rivers[1].end.y());
  EXPECT_EQ(height_map.getTerrainType(20, 20), Game::Map::TerrainType::River);
  EXPECT_NEAR(
      height_map.get_height_at(0.0F, 0.0F), runtime_rivers[0].end.y() - 0.10F, 0.0001F);
  EXPECT_LT(height_map.get_height_at(0.0F, 4.0F), original_shoulder_height);
  EXPECT_EQ(height_map.getTerrainType(20, 24), Game::Map::TerrainType::Mountain);
}

TEST_F(TerrainServiceTest, LakeBodyBlocksItsIrregularEllipseAndRemainsDistinct) {
  Game::Map::MapDefinition map_def;
  map_def.grid = {41, 41, 1.0F};
  map_def.lakes.push_back({QVector3D(0.0F, 0.0F, 0.0F), 14.0F, 8.0F, 25.0F});

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);

  EXPECT_EQ(terrain.get_terrain_type(20, 20), Game::Map::TerrainType::Lake);
  EXPECT_FALSE(terrain.is_walkable(20, 20));
  EXPECT_EQ(terrain.get_height_map()->get_lakes().size(), 1U);
  EXPECT_EQ(terrain.get_terrain_type(2, 2), Game::Map::TerrainType::Flat);
}

TEST_F(TerrainServiceTest, FlatAreaUsesAuthoredRectangleAndClearsExistingHeight) {
  Game::Map::TerrainHeightMap height_map(31, 31, 1.0F);
  const Game::Map::TerrainFeature hill{
      .type = Game::Map::TerrainType::Hill,
      .center_x = 0.0F,
      .center_z = 0.0F,
      .width = 20.0F,
      .depth = 20.0F,
      .height = 4.0F,
  };
  const Game::Map::TerrainFeature clearing{
      .type = Game::Map::TerrainType::Flat,
      .center_x = 0.0F,
      .center_z = 0.0F,
      .width = 8.0F,
      .depth = 4.0F,
      .height = 0.0F,
  };

  height_map.build_from_features({hill, clearing});

  EXPECT_EQ(height_map.getTerrainType(15, 15), Game::Map::TerrainType::Flat);
  EXPECT_FLOAT_EQ(height_map.get_height_at_grid(15, 15), 0.0F);
  EXPECT_EQ(height_map.getTerrainType(15, 19), Game::Map::TerrainType::Hill);
  EXPECT_GT(height_map.get_height_at_grid(15, 19), 0.0F);
}

TEST_F(TerrainServiceTest, RestoringTerrainRebuildsDerivedField) {
  std::vector<float> const heights = {
      0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 2.0F, 0.0F, 2.0F, 4.0F};
  std::vector<Game::Map::TerrainType> const terrain_types(heights.size(),
                                                          Game::Map::TerrainType::Hill);

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.restore_from_serialized(3, 3, 1.0F, heights, terrain_types, {}, {}, {}, {});

  const auto& field = terrain.terrain_field();

  ASSERT_FALSE(field.empty());
  EXPECT_EQ(field.heights, heights);
  EXPECT_GT(field.sample_slope_at(1, 1), 0.0F);
  EXPECT_NE(field.sample_curvature_at(1, 1), 0.0F);
}

TEST_F(TerrainServiceTest, RestoringTerrainUpdatesScatterSources) {
  Game::Map::MapDefinition map_def;
  map_def.world_props.push_back({.type = Game::Map::WorldProp::Type::FireCamp,
                                 .x = 1.0F,
                                 .z = 2.0F,
                                 .intensity = 1.1F,
                                 .radius = 3.5F,
                                 .persistent = true});
  map_def.world_props.push_back({.type = Game::Map::WorldProp::Type::Boulder,
                                 .x = 3.0F,
                                 .z = 4.0F,
                                 .scale = 1.25F,
                                 .rotation = 0.75F});

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);

  std::vector<float> const heights(9, 0.0F);
  std::vector<Game::Map::TerrainType> const terrain_types(heights.size(),
                                                          Game::Map::TerrainType::Flat);
  std::vector<Game::Map::WorldProp> const restored_world_props{
      {.type = Game::Map::WorldProp::Type::FireCamp,
       .x = 5.0F,
       .z = 6.0F,
       .intensity = 0.8F,
       .radius = 2.5F,
       .persistent = false},
      {.type = Game::Map::WorldProp::Type::Tent,
       .x = 7.0F,
       .z = 8.0F,
       .scale = 1.5F,
       .rotation = 1.2F}};

  terrain.restore_from_serialized(
      3, 3, 1.0F, heights, terrain_types, {}, {}, {}, {}, restored_world_props);

  ASSERT_EQ(terrain.world_props().size(), 2U);
  EXPECT_EQ(terrain.world_props().front().type, Game::Map::WorldProp::Type::FireCamp);
  EXPECT_FLOAT_EQ(terrain.world_props().front().x, 5.0F);
  EXPECT_FALSE(terrain.world_props().front().persistent);
  EXPECT_EQ(terrain.world_props().back().type, Game::Map::WorldProp::Type::Tent);
  EXPECT_FLOAT_EQ(terrain.world_props().back().rotation, 1.2F);
  ASSERT_EQ(terrain.authored_world_props().size(), 2U);
  EXPECT_EQ(terrain.authored_world_props().front().type,
            Game::Map::WorldProp::Type::FireCamp);
  EXPECT_EQ(terrain.authored_world_props().back().type,
            Game::Map::WorldProp::Type::Tent);
}

TEST_F(TerrainServiceTest, RestoringTerrainPreservesSeparateAuthoredScatterSeeds) {
  std::vector<float> const heights(9, 0.0F);
  std::vector<Game::Map::TerrainType> const terrain_types(heights.size(),
                                                          Game::Map::TerrainType::Flat);
  std::vector<Game::Map::WorldProp> const runtime_world_props{
      {.id = 7,
       .type = Game::Map::WorldProp::Type::IronOre,
       .x = 7.0F,
       .z = 8.0F,
       .scale = 1.3F,
       .rotation = 0.4F}};
  std::vector<Game::Map::WorldProp> const authored_world_props{
      {.id = 3,
       .type = Game::Map::WorldProp::Type::PineTree,
       .x = 1.0F,
       .z = 2.0F,
       .scale = 1.0F,
       .rotation = 0.1F},
      runtime_world_props.front()};

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.restore_from_serialized(3,
                                  3,
                                  1.0F,
                                  heights,
                                  terrain_types,
                                  {},
                                  {},
                                  {},
                                  {},
                                  runtime_world_props,
                                  authored_world_props);

  ASSERT_EQ(terrain.world_props().size(), 1U);
  EXPECT_EQ(terrain.world_props().front().id, 7U);
  ASSERT_EQ(terrain.authored_world_props().size(), 2U);
  EXPECT_EQ(terrain.authored_world_props().front().id, 3U);
  EXPECT_EQ(terrain.authored_world_props().back().id, 7U);
}

TEST_F(TerrainServiceTest, RestoringLegacyTerrainBackfillsRuntimeHarvestScatter) {
  std::vector<float> const heights(64 * 64, 0.0F);
  std::vector<Game::Map::TerrainType> const terrain_types(heights.size(),
                                                          Game::Map::TerrainType::Flat);
  Game::Map::BiomeSettings biome;
  biome.seed = 42U;
  Game::Map::apply_ground_type_defaults(biome, Game::Map::GroundType::SoilRocky);

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.restore_from_serialized(
      64, 64, 1.0F, heights, terrain_types, {}, {}, {}, biome);

  EXPECT_TRUE(terrain.authored_world_props().empty());
  EXPECT_FALSE(terrain.world_props().empty());
  EXPECT_TRUE(std::any_of(terrain.world_props().begin(),
                          terrain.world_props().end(),
                          [](const Game::Map::WorldProp& prop) {
                            return !prop.persistent &&
                                   Game::Map::is_harvestable_world_prop_type(prop.type);
                          }));
}

TEST_F(TerrainServiceTest, RestoringLegacyTerrainBackfillsTreesAwayFromRoads) {
  std::vector<float> const heights(96 * 96, 0.0F);
  std::vector<Game::Map::TerrainType> const terrain_types(heights.size(),
                                                          Game::Map::TerrainType::Flat);
  std::vector<Game::Map::RoadSegment> const roads{
      {.start = QVector3D(-40.0F, 0.0F, 0.0F),
       .end = QVector3D(40.0F, 0.0F, 0.0F),
       .width = 4.0F}};
  Game::Map::BiomeSettings biome;
  biome.seed = 9001U;
  Game::Map::apply_ground_type_defaults(biome, Game::Map::GroundType::GrassDry);

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.restore_from_serialized(
      96, 96, 1.0F, heights, terrain_types, {}, roads, {}, biome);

  float const clearance = Render::Ground::make_tree_spawn_config().road_clearance;
  EXPECT_GT(runtime_tree_count(terrain), 0U);
  EXPECT_TRUE(runtime_trees_respect_road_clearance(terrain, clearance));
}

TEST_F(TerrainServiceTest, SurfaceHeightResolverUsesFallbackWhenUninitialized) {
  auto& terrain = Game::Map::TerrainService::instance();

  auto const sample = terrain.sample_surface_height(3.0F, -2.0F, 7.5F);

  EXPECT_FLOAT_EQ(sample.world_y, 7.5F);
  EXPECT_EQ(sample.kind, Game::Map::SurfaceHeightKind::Fallback);
  EXPECT_FLOAT_EQ(terrain.resolve_surface_world_y(3.0F, -2.0F, 0.25F, 7.5F), 7.75F);
  EXPECT_EQ(terrain.resolve_surface_world_position(3.0F, -2.0F, 0.25F, 7.5F),
            QVector3D(3.0F, 7.75F, -2.0F));
}

TEST_F(TerrainServiceTest, SurfaceHeightResolverMarksRoadSurface) {
  std::vector<float> const heights(25, 1.0F);
  std::vector<Game::Map::TerrainType> const terrain_types(heights.size(),
                                                          Game::Map::TerrainType::Flat);
  std::vector<Game::Map::RoadSegment> const roads{
      {.start = QVector3D(-2.0F, 0.0F, 0.0F),
       .end = QVector3D(2.0F, 0.0F, 0.0F),
       .width = 2.0F}};

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.restore_from_serialized(
      5, 5, 1.0F, heights, terrain_types, {}, roads, {}, {});

  auto const sample = terrain.sample_surface_height(0.0F, 0.0F);
  float const road_surface_y = Game::Map::road_surface_world_y(1.0F);

  EXPECT_NEAR(sample.world_y, road_surface_y, 0.0001F);
  EXPECT_EQ(sample.kind, Game::Map::SurfaceHeightKind::Road);
  EXPECT_NEAR(terrain.resolve_surface_world_y(0.0F, 0.0F, 0.30F, 0.0F),
              road_surface_y + 0.30F,
              0.0001F);
  EXPECT_EQ(terrain.resolve_surface_world_position(0.5F, -0.5F, 0.30F, 0.0F),
            QVector3D(0.5F, road_surface_y + 0.30F, -0.5F));
}

TEST_F(TerrainServiceTest, IndexedRoadSurfaceMatchesExactRoadGeometryAcrossMap) {
  constexpr int width = 101;
  constexpr int height = 87;
  std::vector<float> const heights(static_cast<std::size_t>(width * height), 1.0F);
  std::vector<Game::Map::TerrainType> const terrain_types(heights.size(),
                                                          Game::Map::TerrainType::Flat);
  std::vector<Game::Map::RoadSegment> const roads{
      {.start = QVector3D(-48.0F, 0.0F, -37.0F),
       .end = QVector3D(47.0F, 0.0F, 35.0F),
       .width = 2.25F},
      {.start = QVector3D(-55.0F, 0.0F, 18.0F),
       .end = QVector3D(54.0F, 0.0F, 18.0F),
       .width = 5.0F},
      {.start = QVector3D(13.0F, 0.0F, -49.0F),
       .end = QVector3D(13.0F, 0.0F, 51.0F),
       .width = 1.5F},
      {.start = QVector3D(-22.0F, 0.0F, 11.0F),
       .end = QVector3D(-22.0F, 0.0F, 11.0F),
       .width = 4.0F}};

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.restore_from_serialized(
      width, height, 1.0F, heights, terrain_types, {}, roads, {}, {});

  for (float z = -54.0F; z <= 54.0F; z += 1.75F) {
    for (float x = -61.0F; x <= 61.0F; x += 1.5F) {
      const bool expected = brute_point_near_road(roads, x, z, 0.0F);
      EXPECT_EQ(terrain.is_point_on_road(x, z), expected)
          << "at (" << x << ", " << z << ')';
      EXPECT_EQ(terrain.is_point_near_road(x, z, 3.5F),
                brute_point_near_road(roads, x, z, 3.5F))
          << "with clearance at (" << x << ", " << z << ')';
    }
  }
}

TEST_F(TerrainServiceTest, SurfaceHeightResolverPrefersBridgeDeckOverRoad) {
  std::vector<float> const heights(81, 1.0F);
  std::vector<Game::Map::TerrainType> const terrain_types(heights.size(),
                                                          Game::Map::TerrainType::Flat);
  std::vector<Game::Map::RoadSegment> const roads{
      {.start = QVector3D(-3.0F, 0.0F, 0.0F),
       .end = QVector3D(3.0F, 0.0F, 0.0F),
       .width = 2.0F}};
  std::vector<Game::Map::Bridge> bridges{{.start = QVector3D(-2.0F, 1.0F, 0.0F),
                                          .end = QVector3D(2.0F, 1.0F, 0.0F),
                                          .width = 2.0F,
                                          .height = 0.6F}};

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.restore_from_serialized(
      9, 9, 1.0F, heights, terrain_types, {}, roads, bridges, {});

  auto const sample = terrain.sample_surface_height(0.0F, 0.0F);

  const auto* height_map = terrain.get_height_map();
  ASSERT_NE(height_map, nullptr);
  ASSERT_FALSE(height_map->get_bridges().empty());
  float const bridge_surface_y =
      Game::Map::bridge_deck_world_y(height_map->get_bridges().front(), 0.5F);

  EXPECT_NEAR(sample.world_y, bridge_surface_y, 0.0001F);
  EXPECT_EQ(sample.kind, Game::Map::SurfaceHeightKind::Bridge);
  EXPECT_NEAR(terrain.resolve_surface_world_y(0.0F, 0.0F, 0.25F, 0.0F),
              bridge_surface_y + 0.25F,
              0.0001F);
}

TEST_F(TerrainServiceTest, EveryPointTheBridgeMaskClaimsResolvesToDeckHeight) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 33;
  map_def.grid.height = 33;
  map_def.grid.tile_size = 1.0F;
  map_def.rivers.push_back(
      {QVector3D(0.0F, 0.0F, -14.0F), QVector3D(0.0F, 0.0F, 14.0F), 6.0F});
  map_def.bridges.push_back({QVector3D(-7.0F, 0.0F, 0.0F),
                             QVector3D(7.0F, 0.0F, 0.0F),
                             Game::Map::k_min_bridge_width,
                             0.6F});

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);

  const auto* height_map = terrain.get_height_map();
  ASSERT_NE(height_map, nullptr);
  ASSERT_FALSE(height_map->get_bridges().empty());

  const float river_surface_y = 0.0F;
  int claimed = 0;

  for (float z = -8.0F; z <= 8.0F; z += 0.25F) {
    for (float x = -14.0F; x <= 14.0F; x += 0.25F) {
      if (!terrain.is_on_bridge(x, z)) {
        continue;
      }
      ++claimed;
      const auto sample = terrain.sample_surface_height(x, z);
      EXPECT_EQ(sample.kind, Game::Map::SurfaceHeightKind::Bridge)
          << "at (" << x << ", " << z << ')';
      EXPECT_GT(sample.world_y, river_surface_y) << "at (" << x << ", " << z << ')';
    }
  }

  EXPECT_GT(claimed, 0);
}

TEST_F(TerrainServiceTest, BridgeWalkabilityRespectsBridgeWidthWhenTileSizeExceedsOne) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 9;
  map_def.grid.height = 9;
  map_def.grid.tile_size = 2.0F;
  map_def.rivers.push_back(
      {QVector3D(0.0F, 0.0F, -8.0F), QVector3D(0.0F, 0.0F, 8.0F), 2.0F});
  map_def.bridges.push_back({QVector3D(-4.0F, 0.0F, 0.0F),
                             QVector3D(4.0F, 0.0F, 0.0F),
                             Game::Map::k_min_bridge_width,
                             0.6F});

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);

  EXPECT_TRUE(terrain.is_on_bridge(0.0F, 0.0F));
  EXPECT_FALSE(terrain.is_on_bridge(0.0F, 6.0F));

  EXPECT_TRUE(terrain.is_walkable(4, 4));
  EXPECT_FALSE(terrain.is_walkable(4, 7));
}

TEST_F(TerrainServiceTest, HillFootprintOnlyExtendsAtItsWalkableEntranceApron) {
  Game::Map::TerrainHeightMap height_map(61, 61, 1.0F);
  Game::Map::TerrainFeature const hill{
      .type = Game::Map::TerrainType::Hill,
      .center_x = 0.0F,
      .center_z = 0.0F,
      .width = 20.0F,
      .depth = 20.0F,
      .height = 4.0F,
  };
  height_map.build_from_features({hill});

  for (auto const& [x, z] : {std::pair{30, 19}, std::pair{41, 30}, std::pair{30, 41}}) {
    EXPECT_FLOAT_EQ(height_map.get_height_at_grid(x, z), 0.0F);
    EXPECT_EQ(height_map.getTerrainType(x, z), Game::Map::TerrainType::Flat);
    EXPECT_TRUE(height_map.is_walkable(x, z));
  }

  EXPECT_GT(height_map.get_height_at_grid(19, 30), 0.0F);
  EXPECT_LT(height_map.get_height_at_grid(19, 30),
            height_map.get_height_at_grid(21, 30));
  EXPECT_LT(height_map.get_height_at_grid(21, 30),
            height_map.get_height_at_grid(23, 30));
  EXPECT_EQ(height_map.getTerrainType(19, 30), Game::Map::TerrainType::Hill);
  EXPECT_TRUE(height_map.isHillEntrance(19, 30));
  EXPECT_TRUE(height_map.is_walkable(19, 30));
}

TEST_F(TerrainServiceTest, TacticalHillKeepsBroadCrownAndNarrowShoulder) {
  Game::Map::TerrainHeightMap height_map(61, 61, 1.0F);
  Game::Map::TerrainFeature const hill{
      .type = Game::Map::TerrainType::Hill,
      .center_x = 0.0F,
      .center_z = 0.0F,
      .width = 20.0F,
      .depth = 20.0F,
      .height = 4.0F,
  };
  height_map.build_from_features({hill});

  EXPECT_FLOAT_EQ(height_map.get_height_at_grid(36, 30), hill.height);
  const float shoulder = height_map.get_height_at_grid(38, 30);
  EXPECT_GT(shoulder, 0.0F);
  EXPECT_LT(shoulder, hill.height);
  EXPECT_FLOAT_EQ(height_map.get_height_at_grid(41, 30), 0.0F);
}

TEST_F(TerrainServiceTest, CampaignHillHeightScalesWithPhysicalFootprint) {
  Game::Map::TerrainHeightMap height_map(161, 161, 1.0F);
  Game::Map::TerrainFeature const hill{
      .type = Game::Map::TerrainType::Hill,
      .center_x = 0.0F,
      .center_z = 0.0F,
      .width = 100.0F,
      .depth = 100.0F,
      .height = 0.4F,
  };
  height_map.build_from_features({hill});

  EXPECT_GT(height_map.get_height_at_grid(80, 80), 16.0F);
  EXPECT_TRUE(height_map.is_walkable(80, 80));
}

TEST_F(TerrainServiceTest, SealBlocksSetupMutationsAndInitializeUnseals) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 8;
  map_def.grid.height = 8;
  map_def.grid.tile_size = 1.0F;
  map_def.world_props.push_back(
      {.type = Game::Map::WorldProp::Type::PineTree, .x = 2.0F, .z = 3.0F});

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);
  EXPECT_FALSE(terrain.is_sealed());

  Game::Map::WorldProp shrine;
  shrine.type = Game::Map::WorldProp::Type::Tent;
  std::uint64_t const unsealed_id = terrain.add_world_prop_at_world(shrine, 0.0F, 0.0F);
  EXPECT_NE(unsealed_id, 0U);
  ASSERT_EQ(terrain.world_props().size(), 2U);

  terrain.seal();
  EXPECT_TRUE(terrain.is_sealed());
  std::uint64_t const world_revision = terrain.world_props_revision();
  std::uint64_t const authored_revision = terrain.authored_world_props_revision();

  EXPECT_EQ(terrain.add_world_prop_at_world(shrine, 1.0F, 1.0F), 0U);
  terrain.remove_non_persistent_props();
  EXPECT_EQ(terrain.world_props().size(), 2U);
  EXPECT_EQ(terrain.world_props_revision(), world_revision);
  EXPECT_EQ(terrain.authored_world_props_revision(), authored_revision);

  auto const tree = terrain.find_tree_near_world(-1.4F, -0.4F);
  ASSERT_TRUE(tree.has_value());
  EXPECT_TRUE(terrain.reserve_world_prop(tree->id));
  terrain.release_world_prop(tree->id);
  EXPECT_FALSE(terrain.is_world_prop_reserved(tree->id));
  EXPECT_TRUE(terrain.harvest_world_prop(tree->id));

  terrain.initialize(map_def);
  EXPECT_FALSE(terrain.is_sealed());
  terrain.seal();
  terrain.clear();
  EXPECT_FALSE(terrain.is_sealed());
}

TEST_F(TerrainServiceTest, SealedTerrainStillTakesPropsRaisedDuringPlay) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 8;
  map_def.grid.height = 8;
  map_def.grid.tile_size = 1.0F;

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);
  terrain.seal();
  std::uint64_t const world_revision = terrain.world_props_revision();

  Game::Map::WorldProp shrine;
  shrine.type = Game::Map::WorldProp::Type::MagicShrine;
  std::uint64_t const id = terrain.add_runtime_world_prop_at_world(shrine, 1.0F, 1.0F);

  EXPECT_NE(id, 0U);
  ASSERT_EQ(terrain.world_props().size(), 1U);
  EXPECT_TRUE(terrain.authored_world_props().empty());
  EXPECT_NE(terrain.world_props_revision(), world_revision);
  EXPECT_TRUE(terrain.remove_world_prop_by_id(id));
  EXPECT_TRUE(terrain.world_props().empty());
}

TEST_F(TerrainServiceTest, TreeHelpersReserveAndHarvestTrees) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 8;
  map_def.grid.height = 8;
  map_def.grid.tile_size = 1.0F;
  map_def.world_props.push_back(
      {.type = Game::Map::WorldProp::Type::PineTree, .x = 2.0F, .z = 3.0F});

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);

  ASSERT_EQ(terrain.world_props().size(), 1U);
  auto const tree = terrain.find_tree_near_world(-1.4F, -0.4F);
  ASSERT_TRUE(tree.has_value());
  EXPECT_EQ(tree->id, terrain.world_props().front().id);

  std::uint64_t const revision_before_harvest = terrain.world_props_revision();

  EXPECT_TRUE(terrain.reserve_world_prop(tree->id));
  EXPECT_FALSE(terrain.reserve_world_prop(tree->id));
  EXPECT_FALSE(terrain.find_tree_near_world(-1.5F, -0.5F).has_value());
  EXPECT_TRUE(terrain.find_tree_by_id(tree->id).has_value());

  EXPECT_TRUE(terrain.harvest_world_prop(tree->id));
  EXPECT_GT(terrain.world_props_revision(), revision_before_harvest);
  EXPECT_TRUE(terrain.world_props().empty());
  EXPECT_FALSE(terrain.find_tree_by_id(tree->id).has_value());
  EXPECT_FALSE(terrain.harvest_world_prop(tree->id));
}

TEST_F(TerrainServiceTest, BoulderLookupReserveAndHarvest) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 8;
  map_def.grid.height = 8;
  map_def.grid.tile_size = 1.0F;
  map_def.world_props.push_back(
      {.type = Game::Map::WorldProp::Type::Boulder, .x = 2.0F, .z = 3.0F});

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);

  ASSERT_EQ(terrain.world_props().size(), 1U);
  auto const boulder = terrain.find_boulder_near_world(-1.4F, -0.4F);
  ASSERT_TRUE(boulder.has_value());
  EXPECT_EQ(boulder->id, terrain.world_props().front().id);

  std::uint64_t const revision_before_harvest = terrain.world_props_revision();

  EXPECT_TRUE(terrain.reserve_world_prop(boulder->id));
  EXPECT_FALSE(terrain.reserve_world_prop(boulder->id));
  EXPECT_FALSE(terrain.find_boulder_near_world(-1.5F, -0.5F).has_value());
  EXPECT_TRUE(terrain.find_boulder_by_id(boulder->id).has_value());

  EXPECT_TRUE(terrain.harvest_world_prop(boulder->id));
  EXPECT_GT(terrain.world_props_revision(), revision_before_harvest);
  EXPECT_TRUE(terrain.world_props().empty());
  EXPECT_FALSE(terrain.find_boulder_by_id(boulder->id).has_value());
  EXPECT_FALSE(terrain.harvest_world_prop(boulder->id));
}

TEST_F(TerrainServiceTest, IronOreLookupReserveAndHarvest) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 8;
  map_def.grid.height = 8;
  map_def.grid.tile_size = 1.0F;
  map_def.world_props.push_back(
      {.type = Game::Map::WorldProp::Type::IronOre, .x = 2.0F, .z = 3.0F});

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);

  ASSERT_EQ(terrain.world_props().size(), 1U);
  auto const iron_ore = terrain.find_iron_ore_near_world(-1.4F, -0.4F);
  ASSERT_TRUE(iron_ore.has_value());
  EXPECT_EQ(iron_ore->id, terrain.world_props().front().id);

  std::uint64_t const revision_before_harvest = terrain.world_props_revision();

  EXPECT_TRUE(terrain.reserve_world_prop(iron_ore->id));
  EXPECT_FALSE(terrain.reserve_world_prop(iron_ore->id));
  EXPECT_FALSE(terrain.find_iron_ore_near_world(-1.5F, -0.5F).has_value());
  EXPECT_TRUE(terrain.find_iron_ore_by_id(iron_ore->id).has_value());

  EXPECT_TRUE(terrain.harvest_world_prop(iron_ore->id));
  EXPECT_GT(terrain.world_props_revision(), revision_before_harvest);
  EXPECT_TRUE(terrain.world_props().empty());
  EXPECT_FALSE(terrain.find_iron_ore_by_id(iron_ore->id).has_value());
  EXPECT_FALSE(terrain.harvest_world_prop(iron_ore->id));
}

TEST_F(TerrainServiceTest, SkirmishLoaderKeepsRuntimeHarvestScatterAvailable) {
  auto& nation_registry = Game::Systems::NationRegistry::instance();
  nation_registry.clear();
  Game::Systems::initialize_default_content(nation_registry);
  Game::Systems::OwnerRegistry::instance().clear();

  Engine::Core::World world;
  Render::GL::Renderer renderer(Render::ShaderQuality::None);
  Render::GL::Camera camera;
  App::Core::SkirmishLoader loader(world, renderer, camera);

  int selected_player_id = 1;
  auto const result = loader.start(
      QStringLiteral("assets/maps/map_forest.json"), {}, 1, false, selected_player_id);

  ASSERT_TRUE(result.ok) << result.error_message.toStdString();

  auto& terrain = Game::Map::TerrainService::instance();
  EXPECT_GT(terrain.world_props().size(), terrain.authored_world_props().size());
  EXPECT_TRUE(std::any_of(terrain.world_props().begin(),
                          terrain.world_props().end(),
                          [](const Game::Map::WorldProp& prop) {
                            return !prop.persistent &&
                                   Game::Map::is_harvestable_world_prop_type(prop.type);
                          }));
}

TEST_F(TerrainServiceTest, ProceduralScatterOptOutsSuppressTheirSpecies) {
  const auto count_type = [](const std::vector<Game::Map::WorldProp>& props,
                             Game::Map::WorldProp::Type type) {
    return std::count_if(
        props.begin(), props.end(), [type](const Game::Map::WorldProp& prop) {
          return prop.type == type;
        });
  };

  const auto count_trees =
      [&count_type](const std::vector<Game::Map::WorldProp>& props) {
        return count_type(props, Game::Map::WorldProp::Type::PineTree) +
               count_type(props, Game::Map::WorldProp::Type::OliveTree);
      };

  const auto build_height_map = [](Game::Map::GroundType ground_type,
                                   Game::Map::BiomeSettings& out_biome) {
    Game::Map::MapDefinition map_def;
    map_def.grid.width = 96;
    map_def.grid.height = 96;
    map_def.grid.tile_size = 1.0F;
    Game::Map::apply_ground_type_defaults(map_def.biome, ground_type);
    map_def.biome.seed = 4242U;
    map_def.biome.ground_irregularity_enabled = true;
    map_def.biome.irregularity_amplitude =
        std::max(0.65F, map_def.biome.irregularity_amplitude);
    out_biome = map_def.biome;

    map_def.biome.procedural_boulders_enabled = false;
    map_def.biome.procedural_iron_ore_enabled = false;
    map_def.biome.procedural_trees_enabled = false;

    auto& terrain = Game::Map::TerrainService::instance();
    terrain.initialize(map_def);
    return terrain.get_height_map();
  };

  Game::Map::BiomeSettings rocky_biome;
  const auto* rocky_height_map =
      build_height_map(Game::Map::GroundType::SoilRocky, rocky_biome);
  ASSERT_NE(rocky_height_map, nullptr);

  const auto minerals_baseline = Game::Map::generate_procedural_world_props(
      *rocky_height_map, rocky_biome, Game::Map::CoordSystem::World, {});
  ASSERT_GT(count_type(minerals_baseline, Game::Map::WorldProp::Type::Boulder), 0);
  ASSERT_GT(count_type(minerals_baseline, Game::Map::WorldProp::Type::IronOre), 0);

  auto no_minerals = rocky_biome;
  no_minerals.procedural_boulders_enabled = false;
  no_minerals.procedural_iron_ore_enabled = false;
  const auto without_minerals = Game::Map::generate_procedural_world_props(
      *rocky_height_map, no_minerals, Game::Map::CoordSystem::World, {});
  EXPECT_EQ(count_type(without_minerals, Game::Map::WorldProp::Type::Boulder), 0);
  EXPECT_EQ(count_type(without_minerals, Game::Map::WorldProp::Type::IronOre), 0);
  EXPECT_EQ(count_trees(without_minerals), count_trees(minerals_baseline));

  Game::Map::BiomeSettings forest_biome;
  const auto* forest_height_map =
      build_height_map(Game::Map::GroundType::ForestMud, forest_biome);
  ASSERT_NE(forest_height_map, nullptr);

  const auto trees_baseline = Game::Map::generate_procedural_world_props(
      *forest_height_map, forest_biome, Game::Map::CoordSystem::World, {});
  ASSERT_GT(count_trees(trees_baseline), 0);

  auto no_trees = forest_biome;
  no_trees.procedural_trees_enabled = false;
  const auto without_trees = Game::Map::generate_procedural_world_props(
      *forest_height_map, no_trees, Game::Map::CoordSystem::World, {});
  EXPECT_EQ(count_trees(without_trees), 0);
  EXPECT_EQ(count_type(without_trees, Game::Map::WorldProp::Type::Boulder),
            count_type(trees_baseline, Game::Map::WorldProp::Type::Boulder));
}

} // namespace

TEST(RiverBank, LandBelowTheBedIsRaisedToMeetIt) {

  Game::Map::TerrainHeightMap map(96, 96, 1.0F);
  map.build_from_features({});

  std::vector<Game::Map::RiverSegment> rivers{
      Game::Map::RiverSegment{{-40.0F, 3.0F, 0.0F}, {40.0F, 3.0F, 0.0F}, 6.0F}};
  rivers.front().elevation_mode = Game::Map::WaterElevationMode::Authored;
  map.add_river_segments(rivers);

  constexpr float k_step = 0.5F;
  constexpr float k_max_bank_step = 0.55F;

  float worst = 0.0F;
  float worst_z = 0.0F;
  for (float z = -18.0F; z + k_step <= 18.0F; z += k_step) {
    const float here = map.get_base_height_at(0.0F, z);
    const float next = map.get_base_height_at(0.0F, z + k_step);
    const float step = std::abs(next - here);
    if (step > worst) {
      worst = step;
      worst_z = z;
    }
  }

  EXPECT_LE(worst, k_max_bank_step)
      << "the bank steps " << worst << " m over " << k_step << " m at z=" << worst_z
      << "; a river perched above its land must be embanked, not cliffed";
}

TEST(BridgeApproach, TheArchLeavesTheBankFlat) {

  const float slope_at_start =
      (Game::Map::bridge_arch_curve(0.001F) - Game::Map::bridge_arch_curve(0.0F)) /
      0.001F;
  const float slope_at_end =
      (Game::Map::bridge_arch_curve(1.0F) - Game::Map::bridge_arch_curve(0.999F)) /
      0.001F;
  EXPECT_NEAR(slope_at_start, 0.0F, 0.02F)
      << "the deck profile leaves the bank at a slope, which renders as a step";
  EXPECT_NEAR(slope_at_end, 0.0F, 0.02F);
  EXPECT_NEAR(Game::Map::bridge_arch_curve(0.5F), 1.0F, 1.0e-3F);
}

TEST(BridgeApproach, DeckMeetsTheBankAtAWalkableGrade) {

  Game::Map::TerrainHeightMap map(128, 128, 1.0F);
  map.build_from_features({});
  std::vector<Game::Map::RiverSegment> rivers{
      Game::Map::RiverSegment{{-45.0F, 0.0F, 16.0F}, {45.0F, 0.0F, 16.0F}, 6.0F}};
  map.add_river_segments(rivers);
  std::vector<Game::Map::Bridge> bridges{
      Game::Map::Bridge{{-2.0F, 0.0F, 10.5F}, {-2.0F, 0.0F, 21.5F}, 4.5F, 0.45F}};
  map.add_bridges(bridges);

  const auto& fitted = map.get_bridges();
  ASSERT_FALSE(fitted.empty());
  const auto& bridge = fitted.front();
  const float span = (bridge.end - bridge.start).length();
  ASSERT_GT(span, 1.0F);

  constexpr float k_entry_run = 1.0F;
  constexpr float k_max_entry_grade = 0.12F;
  constexpr float k_max_deck_grade = 0.28F;

  const float step = 0.25F;
  float worst_entry = 0.0F;
  float worst_deck = 0.0F;
  for (float d = 0.0F; d + step <= span; d += step) {
    const float here = Game::Map::bridge_deck_world_y(bridge, d / span);
    const float next = Game::Map::bridge_deck_world_y(bridge, (d + step) / span);
    const float grade = std::abs(next - here) / step;
    worst_deck = std::max(worst_deck, grade);
    if (d < k_entry_run || d > span - k_entry_run - step) {
      worst_entry = std::max(worst_entry, grade);
    }
  }

  EXPECT_LE(worst_entry, k_max_entry_grade)
      << "the first metre of deck climbs at " << worst_entry
      << ", which reads as a step rather than an approach";
  EXPECT_LE(worst_deck, k_max_deck_grade)
      << "the deck's steepest grade is " << worst_deck;

  const float bank = map.get_base_height_at(bridge.start.x(), bridge.start.z());
  const float entry_deck = Game::Map::bridge_deck_world_y(bridge, 0.0F);
  EXPECT_LT(entry_deck - bank, 0.35F)
      << "the deck starts " << (entry_deck - bank) << " m above the bank";
}

TEST(TerrainServiceRevision, TwoMatchesNeverShareARevision) {
  Game::Map::MapDefinition first_map;
  first_map.grid.width = 8;
  first_map.grid.height = 8;
  first_map.grid.tile_size = 1.0F;
  first_map.world_props.push_back(
      {.type = Game::Map::WorldProp::Type::PineTree, .x = 2.0F, .z = 3.0F});
  Game::Map::MapDefinition second_map = first_map;
  second_map.world_props.front().x = 5.0F;

  Game::Map::TerrainService first;
  Game::Map::TerrainService second;
  first.initialize(first_map);
  second.initialize(second_map);

  EXPECT_NE(first.world_props_revision(), second.world_props_revision())
      << "a cache keyed on the revision would hand the second match the first "
         "match's props";
  EXPECT_NE(first.navigation_topology_revision(),
            second.navigation_topology_revision());

  const auto before_clear = first.world_props_revision();
  first.clear();
  first.initialize(second_map);
  EXPECT_NE(first.world_props_revision(), before_clear);
  EXPECT_NE(first.world_props_revision(), second.world_props_revision());
}
