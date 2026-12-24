#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>
#include <vector>

#include "game/map/biome_settings.h"
#include "game/map/map_loader.h"
#include "game/map/procedural_tree_generation.h"
#include "game/map/scatter/ground_utils.h"
#include "game/map/scatter/tree_scatter_walk.h"
#include "game/map/terrain.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "render/frame/decoration_gpu.h"
#include "render/frame/world_view.h"
#include "render/geom/instance_block.h"
#include "render/ground/biome_renderer.h"
#include "render/ground/boulder_renderer.h"
#include "render/ground/dead_tree_renderer.h"
#include "render/ground/firecamp_renderer.h"
#include "render/ground/iron_ore_renderer.h"
#include "render/ground/magic_shrine_renderer.h"
#include "render/ground/plant_renderer.h"
#include "render/ground/scatter_renderer_state.h"
#include "render/ground/scatter_runtime.h"
#include "render/ground/stone_ground_fit.h"
#include "render/ground/stone_renderer.h"
#include "render/ground/terrain_scatter_manager.h"
#include "render/ground/tree_renderer.h"

namespace {

auto find_repo_root() -> std::filesystem::path {
  auto path = std::filesystem::current_path();
  while (!path.empty()) {
    if (std::filesystem::exists(path / "assets" / "maps" /
                                "map_campania_campaign.json") &&
        std::filesystem::exists(path / "render" / "ground" /
                                "terrain_scatter_manager.cpp")) {
      return path;
    }
    const auto parent = path.parent_path();
    if (parent == path) {
      break;
    }
    path = parent;
  }
  return std::filesystem::current_path();
}

auto make_tree_map_definition(Game::Map::GroundType ground_type,
                              std::uint32_t seed) -> Game::Map::MapDefinition {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 72;
  map_def.grid.height = 72;
  map_def.grid.tile_size = 1.0F;
  Game::Map::apply_ground_type_defaults(map_def.biome, ground_type);
  map_def.biome.seed = seed;
  map_def.biome.ground_irregularity_enabled = true;
  map_def.biome.irregularity_amplitude =
      std::max(0.65F, map_def.biome.irregularity_amplitude);
  return map_def;
}

TEST(ScatterRuntimeTest, DryGrassColorKeepsContrastOnMediterraneanSoil) {
  QVector3D const soil{0.52F, 0.44F, 0.32F};
  QVector3D const yellow_blade{0.78F, 0.72F, 0.45F};

  QVector3D const adjusted = Render::Ground::contrast_grass_blade_color(
      yellow_blade, soil, Game::Map::GroundType::GrassDry, 0.85F);

  EXPECT_LT(Render::Ground::color_luminance(adjusted),
            Render::Ground::color_luminance(soil) - 0.055F);
  EXPECT_LT(adjusted.y(), yellow_blade.y());
  EXPECT_GT(adjusted.y(), adjusted.x() + 0.01F);
}

TEST(ScatterRuntimeTest, GreenGrassBladesSitDeeperThanTheGroundTheyGrowFrom) {
  QVector3D const soil{0.28F, 0.24F, 0.18F};
  QVector3D const blade{0.30F, 0.60F, 0.28F};

  QVector3D const adjusted = Render::Ground::contrast_grass_blade_color(
      blade, soil, Game::Map::GroundType::SoilFertile, 0.85F);

  EXPECT_LT(Render::Ground::color_luminance(adjusted),
            Render::Ground::color_luminance(blade));

  auto green_excess = [](const QVector3D& color) {
    return color.y() - std::max(color.x(), color.z());
  };
  EXPECT_GT(green_excess(adjusted) /
                std::max(Render::Ground::color_luminance(adjusted), 1e-4F),
            green_excess(blade) /
                std::max(Render::Ground::color_luminance(blade), 1e-4F));
}

TEST(ScatterRuntimeTest, GrassBladeToningDiffersBetweenBiomes) {
  QVector3D const soil{0.28F, 0.24F, 0.18F};
  QVector3D const blade{0.30F, 0.60F, 0.28F};

  QVector3D const fertile = Render::Ground::contrast_grass_blade_color(
      blade, soil, Game::Map::GroundType::SoilFertile, 0.5F);
  QVector3D const alpine = Render::Ground::contrast_grass_blade_color(
      blade, soil, Game::Map::GroundType::AlpineMix, 0.5F);
  QVector3D const dry = Render::Ground::contrast_grass_blade_color(
      blade, soil, Game::Map::GroundType::GrassDry, 0.5F);

  EXPECT_GT((fertile - alpine).length(), 0.02F);
  EXPECT_GT((fertile - dry).length(), 0.02F);
  EXPECT_GT((alpine - dry).length(), 0.02F);
}

TEST(ScatterRuntimeTest, SyncPacksVisibleInstancesIntoEachChunkBlockWithoutGl) {
  Render::Ground::Scatter::FilteredRendererState<QVector3D, int> state;
  state.instances = {QVector3D{1.0F, 0.0F, 1.0F},
                     QVector3D{2.0F, 0.0F, 2.0F},
                     QVector3D{100.0F, 0.0F, 100.0F}};
  state.instance_count = state.instances.size();
  state.instances_dirty = true;
  const auto position = [](const QVector3D& p) {
    return p;
  };

  Render::Ground::Scatter::prepare_filtered_blocks(state, position);
  ASSERT_EQ(state.spatial_chunks.size(), 2U);
  std::size_t reserved = 0;
  Render::Ground::Scatter::for_each_filtered_block(
      state, [&](const Render::GL::InstanceBlock& block) {
        reserved += block.reserved_bytes();
        EXPECT_TRUE(block.empty()) << "preparing reserves; it fills nothing yet";
      });
  EXPECT_EQ(reserved, 3U * sizeof(QVector3D));

  EXPECT_EQ(Render::Ground::Scatter::sync_filtered_state(state, position, nullptr), 3U);
  std::size_t packed = 0;
  std::vector<std::uint64_t> versions;
  for (const auto& chunk : state.spatial_chunks) {
    ASSERT_NE(chunk.block, nullptr);
    EXPECT_EQ(chunk.block->size_bytes(), chunk.visible_count * sizeof(QVector3D));
    packed += chunk.block->size_bytes();
    versions.push_back(chunk.block->version());
  }
  EXPECT_EQ(packed, 3U * sizeof(QVector3D));

  (void)Render::Ground::Scatter::sync_filtered_state(state, position, nullptr);
  for (std::size_t i = 0; i < state.spatial_chunks.size(); ++i) {
    EXPECT_EQ(state.spatial_chunks[i].block->version(), versions[i])
        << "an unchanged frame must not hand the backend new bytes";
  }
}

TEST(ScatterRuntimeTest, FilteredRendererStateResetClearsVisibilityState) {
  Render::Ground::Scatter::FilteredRendererState<Render::GL::PlantInstanceGpu,
                                                 Render::GL::FoliageBatchParams>
      state;
  state.instances.push_back({QVector4D(0.0F, 0.0F, 0.0F, 1.0F),
                             QVector4D(1.0F, 1.0F, 1.0F, 0.0F),
                             QVector4D(0.0F, 0.0F, 0.0F, 0.0F)});
  state.visible_instances = state.instances;
  state.instance_count = 1;
  state.instances_dirty = true;
  state.cached_visibility_version = 7;
  state.visibility_dirty = false;

  state.reset_instances();

  EXPECT_TRUE(state.instances.empty());
  EXPECT_TRUE(state.visible_instances.empty());
  EXPECT_EQ(state.instance_count, 0U);
  EXPECT_FALSE(state.instances_dirty);
  EXPECT_EQ(state.cached_visibility_version, 0U);
  EXPECT_TRUE(state.visibility_dirty);
  EXPECT_TRUE(state.is_gpu_ready());
  EXPECT_FALSE(state.last_sync_stats.did_upload_or_rebuild());
}

TEST(ScatterRuntimeTest, SyncStatsAggregateUploadAndRebuildCounters) {
  Render::Ground::Scatter::SyncStats stats;
  stats.visibility_rebuilds = 1;
  stats.buffer_uploads = 2;

  Render::Ground::Scatter::SyncStats more;
  more.buffer_resets = 3;
  stats += more;

  EXPECT_TRUE(stats.did_upload_or_rebuild());
  EXPECT_EQ(stats.visibility_rebuilds, 1U);
  EXPECT_EQ(stats.buffer_uploads, 2U);
  EXPECT_EQ(stats.buffer_resets, 3U);
}

TEST(ScatterRuntimeTest, BiomeRendererConfiguresLargeTerrainWithoutReallocationCrash) {
  Game::Map::TerrainHeightMap const height_map(160, 160, 1.0F);
  Game::Map::BiomeSettings const biome_settings;

  Render::GL::BiomeRenderer renderer;
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(height_map, biome_settings);

  EXPECT_GT(renderer.instance_count(), 0U);

  renderer.configure(height_map, biome_settings);
  EXPECT_GT(renderer.instance_count(), 0U);
}

TEST(ScatterRuntimeTest, MeadowCoverIsDenseOnSmallMapsAndBudgetedOnHugeOnes) {
  Game::Map::BiomeSettings fertile;
  Game::Map::apply_ground_type_defaults(fertile, Game::Map::GroundType::SoilFertile);
  auto const tufts_for = [&](int size) {
    Game::Map::TerrainHeightMap const height_map(size, size, 1.0F);
    Render::GL::BiomeRenderer renderer;
    renderer.set_world_view(
        Render::WorldView::of(Game::Session::SessionContext::active()));
    renderer.configure(height_map, fertile);
    return renderer.instance_count();
  };

  const auto small = tufts_for(96);
  EXPECT_GT(small, 96U * 96U)
      << "a fertile meadow needs more than one tuft a square metre to read as grass";

  const auto huge = tufts_for(800);
  EXPECT_LT(huge, 1'500'000U)
      << "the largest campaign maps must stay inside the ground-cover budget";
  EXPECT_GT(huge, 400'000U);
}

TEST(ScatterRuntimeTest, LargeRockyMapsGrowBouldersAndLogsAsWorldProps) {
  Game::Map::TerrainHeightMap const height_map(96, 96, 1.0F);
  Game::Map::BiomeSettings biome_settings;
  Game::Map::apply_ground_type_defaults(biome_settings,
                                        Game::Map::GroundType::SoilRocky);
  biome_settings.seed = 4242U;
  biome_settings.rock_exposure = 0.85F;
  biome_settings.moisture_level = 0.20F;
  biome_settings.plant_density = 0.35F;

  auto const world_props = Game::Map::generate_procedural_world_props(
      height_map, biome_settings, Game::Map::CoordSystem::Grid, {});

  Render::GL::BoulderRenderer boulders;
  boulders.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  boulders.configure(height_map, biome_settings, world_props);
  EXPECT_GT(boulders.instance_count(), 0U);

  Render::GL::DeadTreeRenderer dead_trees;
  dead_trees.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  dead_trees.configure(height_map, biome_settings, world_props);
  EXPECT_GT(dead_trees.instance_count(), 0U);
}

TEST(ScatterRuntimeTest, CampaniaCampaignMaintainsRichNaturalScatter) {
  const auto root = find_repo_root();
  Game::Map::MapDefinition map_def;
  QString error;
  ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(
      QString::fromStdString(
          (root / "assets" / "maps" / "map_campania_campaign.json").string()),
      map_def,
      &error))
      << error.toStdString();

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);
  auto const* height_map = terrain.get_height_map();
  ASSERT_NE(height_map, nullptr);

  Render::GL::PlantRenderer plants;
  plants.set_world_view(Render::WorldView::of(Game::Session::SessionContext::active()));
  plants.configure(*height_map, map_def.biome, map_def.world_props);
  Render::GL::StoneRenderer stones;
  stones.set_world_view(Render::WorldView::of(Game::Session::SessionContext::active()));
  stones.configure(*height_map, map_def.biome, map_def.world_props);
  Render::GL::BoulderRenderer boulders;
  boulders.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  boulders.configure(*height_map, map_def.biome, terrain.world_props());

  EXPECT_GE(plants.instance_count(), 2500U);
  EXPECT_LE(plants.instance_count(), 7000U);
  EXPECT_GE(stones.instance_count(), 140U);
  EXPECT_LE(stones.instance_count(), 900U);
  EXPECT_GE(boulders.instance_count(), 200U);
  EXPECT_LE(boulders.instance_count(), 600U);

  terrain.clear();
}

TEST(ScatterRuntimeTest, CampfiresOnHillsidesSitOnTheGround) {
  const auto root = find_repo_root();
  constexpr float k_tolerance = 0.03F;
  for (const char* map_name : {"hillside_campfires.json"}) {
    SCOPED_TRACE(map_name);
    Game::Map::MapDefinition map_def;
    QString error;
    ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(
        QString::fromStdString(
            (root / "tests" / "render" / "fixtures" / map_name).string()),
        map_def,
        &error))
        << error.toStdString();

    auto& terrain = Game::Map::TerrainService::instance();
    terrain.initialize(map_def);
    auto const* height_map = terrain.get_height_map();
    ASSERT_NE(height_map, nullptr);

    Render::GL::FireCampRenderer fires;
    fires.set_world_view(
        Render::WorldView::of(Game::Session::SessionContext::active()));
    fires.configure(*height_map, map_def.biome, terrain.world_props());
    ASSERT_GT(fires.camps().size(), 0U);
    ASSERT_EQ(fires.camps().size(), fires.camp_decor().size());

    auto ground = [&terrain](const QVector3D& point) {
      return terrain.resolve_surface_world_y(point.x(), point.z());
    };

    int hillside_camps = 0;
    for (const auto& camp : fires.camps()) {
      const QVector3D centre = camp.pos_intensity.toVector3D();
      const float rise =
          std::max(std::abs(ground(centre + QVector3D(1.0F, 0.0F, 0.0F)) -
                            ground(centre - QVector3D(1.0F, 0.0F, 0.0F))),
                   std::abs(ground(centre + QVector3D(0.0F, 0.0F, 1.0F)) -
                            ground(centre - QVector3D(0.0F, 0.0F, 1.0F))));
      hillside_camps += rise > 0.3F ? 1 : 0;
      EXPECT_NEAR(centre.y(), ground(centre), k_tolerance)
          << "the flame at (" << centre.x() << ", " << centre.z()
          << ") does not stand on the ground";
    }

    using Kind = Render::GL::FireCampRenderer::DecorKind;
    for (const auto& decor : fires.camp_decor()) {
      for (const auto& piece : decor.cylinders) {
        const QVector3D middle = (piece.start + piece.end) * 0.5F;
        for (const QVector3D& point : {piece.start, piece.end, middle}) {
          const float above = point.y() - ground(point);
          EXPECT_GT(above, -k_tolerance)
              << "a campfire piece at (" << point.x() << ", " << point.z()
              << ") is buried past its middle by " << -above;
          if (piece.kind != Kind::Log) {
            EXPECT_LT(above, k_tolerance + piece.radius * 2.8F)
                << "a campfire piece at (" << point.x() << ", " << point.z()
                << ") floats " << (above - piece.radius) << " above the ground";
          }
        }
        if (piece.kind == Kind::Log && piece.ember_weight == 0.0F) {
          EXPECT_LT(piece.start.y() - piece.radius, ground(piece.start) + k_tolerance)
              << "a log foot at (" << piece.start.x() << ", " << piece.start.z()
              << ") does not touch the ground";
        }
      }
      for (const auto& stone : decor.stones) {
        const float above = stone.centre.y() - ground(stone.centre);
        EXPECT_GT(above, -k_tolerance)
            << "a hearth stone at (" << stone.centre.x() << ", " << stone.centre.z()
            << ") is buried past its middle by " << -above;
        EXPECT_LT(above - stone.half_height, k_tolerance)
            << "a hearth stone at (" << stone.centre.x() << ", " << stone.centre.z()
            << ") floats " << (above - stone.half_height) << " above the ground";
      }
    }
    EXPECT_GE(hillside_camps, 3) << "the fixture no longer puts campfires on slopes";
    terrain.clear();
  }
}

TEST(ScatterRuntimeTest, RuntimePropRefreshDoesNotRescatterPlantsOrStones) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 64;
  map_def.grid.height = 64;
  map_def.grid.tile_size = 1.0F;
  map_def.biome.seed = 4242U;
  Game::Map::apply_ground_type_defaults(map_def.biome,
                                        Game::Map::GroundType::SoilRocky);
  map_def.world_props.push_back(
      {.type = Game::Map::WorldProp::Type::PineTree, .x = 20.0F, .z = 20.0F});
  map_def.world_props.push_back(
      {.type = Game::Map::WorldProp::Type::Boulder, .x = 24.0F, .z = 24.0F});
  map_def.world_props.push_back(
      {.type = Game::Map::WorldProp::Type::IronOre, .x = 28.0F, .z = 28.0F});

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);
  auto const* height_map = terrain.get_height_map();
  ASSERT_NE(height_map, nullptr);

  Render::GL::TerrainScatterManager scatter;
  scatter.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  scatter.configure(*height_map,
                    terrain.biome_settings(),
                    terrain.authored_world_props(),
                    terrain.world_props());

  const std::size_t plant_count_before = scatter.plant()->instance_count();
  const std::size_t stone_count_before = scatter.stone()->instance_count();
  const std::size_t pine_count_before =
      scatter.tree(Game::Map::TreeSpecies::Pine)->instance_count();
  const std::size_t boulder_count_before = scatter.boulder()->instance_count();
  const std::size_t iron_ore_count_before = scatter.iron_ore()->instance_count();

  ASSERT_GT(pine_count_before, 0U);
  ASSERT_GT(boulder_count_before, 0U);
  ASSERT_GT(iron_ore_count_before, 0U);

  std::uint64_t harvested_tree_id = 0;
  std::uint64_t harvested_boulder_id = 0;
  std::uint64_t harvested_iron_ore_id = 0;
  for (const auto& prop : terrain.world_props()) {
    if (harvested_tree_id == 0 && prop.type == Game::Map::WorldProp::Type::PineTree) {
      harvested_tree_id = prop.id;
    } else if (harvested_boulder_id == 0 &&
               prop.type == Game::Map::WorldProp::Type::Boulder) {
      harvested_boulder_id = prop.id;
    } else if (harvested_iron_ore_id == 0 &&
               prop.type == Game::Map::WorldProp::Type::IronOre) {
      harvested_iron_ore_id = prop.id;
    }
  }

  ASSERT_NE(harvested_tree_id, 0U);
  ASSERT_NE(harvested_boulder_id, 0U);
  ASSERT_NE(harvested_iron_ore_id, 0U);

  EXPECT_TRUE(terrain.harvest_world_prop(harvested_tree_id));
  EXPECT_TRUE(terrain.harvest_world_prop(harvested_boulder_id));
  EXPECT_TRUE(terrain.harvest_world_prop(harvested_iron_ore_id));

  scatter.refresh_runtime_world_props(terrain.world_props());

  EXPECT_EQ(scatter.plant()->instance_count(), plant_count_before);
  EXPECT_EQ(scatter.stone()->instance_count(), stone_count_before);
  EXPECT_LT(scatter.tree(Game::Map::TreeSpecies::Pine)->instance_count(),
            pine_count_before);
  EXPECT_LT(scatter.boulder()->instance_count(), boulder_count_before);
  EXPECT_LT(scatter.iron_ore()->instance_count(), iron_ore_count_before);

  terrain.clear();
}

TEST(ScatterRuntimeTest, ProceduralPinesRestOnResolvedSurfaceWithReducedScaleRange) {
  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(make_tree_map_definition(Game::Map::GroundType::ForestMud, 1337U));
  auto const* height_map = terrain.get_height_map();
  ASSERT_NE(height_map, nullptr);

  Render::GL::TreeRenderer renderer(Game::Map::TreeSpecies::Pine);
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(*height_map, terrain.biome_settings(), terrain.world_props());

  ASSERT_GT(renderer.instance_count(), 0U);

  auto const scatter_rules =
      Game::Map::make_scatter_rules(terrain.biome_settings().ground_type);
  for (auto const& instance : renderer.instances_for_test()) {

    float const surface_y = terrain.resolve_surface_world_y(
        instance.pos_scale.x(), instance.pos_scale.z(), 0.0F, 0.0F);
    EXPECT_LE(instance.pos_scale.y(), surface_y + 0.001F);
    EXPECT_GE(instance.pos_scale.y(),
              surface_y - 0.35F * instance.pos_scale.w() - 0.001F);
    EXPECT_LE(instance.pos_scale.w(),
              scatter_rules.tree(Game::Map::TreeSpecies::Pine).scale_max *
                      height_map->get_tile_size() * 1.18F +
                  0.001F);
  }

  terrain.clear();
}

TEST(ScatterRuntimeTest, ProceduralOlivesRestOnResolvedSurfaceWithReducedScaleRange) {
  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(make_tree_map_definition(Game::Map::GroundType::GrassDry, 4242U));
  auto const* height_map = terrain.get_height_map();
  ASSERT_NE(height_map, nullptr);

  Render::GL::TreeRenderer renderer(Game::Map::TreeSpecies::Olive);
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.configure(*height_map, terrain.biome_settings(), terrain.world_props());

  ASSERT_GT(renderer.instance_count(), 0U);

  auto const scatter_rules =
      Game::Map::make_scatter_rules(terrain.biome_settings().ground_type);
  for (auto const& instance : renderer.instances_for_test()) {

    float const surface_y = terrain.resolve_surface_world_y(
        instance.pos_scale.x(), instance.pos_scale.z(), 0.0F, 0.0F);
    EXPECT_LE(instance.pos_scale.y(), surface_y + 0.001F);
    EXPECT_GE(instance.pos_scale.y(),
              surface_y - 0.35F * instance.pos_scale.w() - 0.001F);
    EXPECT_LE(instance.pos_scale.w(),
              scatter_rules.tree(Game::Map::TreeSpecies::Olive).scale_max *
                      height_map->get_tile_size() * 1.22F +
                  0.001F);
  }

  terrain.clear();
}

TEST(ScatterRuntimeTest, EveryTreeSpeciesScattersOnAGroundTypeThatAllowsIt) {
  struct Case {
    Game::Map::TreeSpecies species;
    Game::Map::GroundType ground_type;
    std::uint32_t seed;
  };
  const std::array<Case, 4> cases{{
      {Game::Map::TreeSpecies::Pine, Game::Map::GroundType::ForestMud, 1337U},
      {Game::Map::TreeSpecies::Olive, Game::Map::GroundType::GrassDry, 4242U},
      {Game::Map::TreeSpecies::Cypress, Game::Map::GroundType::SoilFertile, 5150U},
      {Game::Map::TreeSpecies::Palm, Game::Map::GroundType::GrassDry, 6301U},
  }};

  auto& terrain = Game::Map::TerrainService::instance();
  for (const auto& test_case : cases) {
    terrain.initialize(make_tree_map_definition(test_case.ground_type, test_case.seed));
    auto const* height_map = terrain.get_height_map();
    ASSERT_NE(height_map, nullptr);

    Render::GL::TreeRenderer renderer(test_case.species);
    renderer.set_world_view(
        Render::WorldView::of(Game::Session::SessionContext::active()));
    renderer.configure(*height_map, terrain.biome_settings(), terrain.world_props());

    EXPECT_GT(renderer.instance_count(), 0U)
        << "tree species " << static_cast<int>(test_case.species)
        << " is allowed on its ground type but scattered nothing";
    terrain.clear();
  }
}

TEST(ScatterRuntimeTest, RuntimePlantedShrineReachesTheScatterPass) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 48;
  map_def.grid.height = 48;
  map_def.grid.tile_size = 1.0F;
  map_def.biome.seed = 909U;

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);
  auto const* height_map = terrain.get_height_map();
  ASSERT_NE(height_map, nullptr);

  Render::GL::TerrainScatterManager scatter;
  scatter.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  scatter.configure(*height_map,
                    terrain.biome_settings(),
                    terrain.authored_world_props(),
                    terrain.world_props());
  ASSERT_EQ(scatter.magic_shrine()->instance_count(), 0U);

  Game::Map::WorldProp shrine;
  shrine.type = Game::Map::WorldProp::Type::MagicShrine;
  ASSERT_NE(terrain.add_world_prop_at_world(shrine, 4.0F, -3.0F), 0U);

  scatter.refresh_runtime_world_props(terrain.world_props());

  EXPECT_EQ(scatter.magic_shrine()->instance_count(), 1U)
      << "an undead zone that plants its shrine mid-run must still be drawn";

  terrain.clear();
}

TEST(ScatterRuntimeTest, SolidScatterDrawsOnlyTheSimulationsWorldProps) {
  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(make_tree_map_definition(Game::Map::GroundType::ForestMud, 8081U));
  auto const* height_map = terrain.get_height_map();
  ASSERT_NE(height_map, nullptr);
  auto world_props = terrain.world_props();
  auto count_of = [&world_props](Game::Map::WorldProp::Type type) {
    return static_cast<std::size_t>(
        std::count_if(world_props.begin(), world_props.end(), [type](const auto& p) {
          return p.type == type;
        }));
  };

  Render::GL::TreeRenderer pines(Game::Map::TreeSpecies::Pine);
  pines.set_world_view(Render::WorldView::of(Game::Session::SessionContext::active()));
  Render::GL::BoulderRenderer boulders;
  boulders.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  Render::GL::DeadTreeRenderer dead_trees;
  dead_trees.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  pines.configure(*height_map, terrain.biome_settings(), world_props);
  boulders.configure(*height_map, terrain.biome_settings(), world_props);
  dead_trees.configure(*height_map, terrain.biome_settings(), world_props);

  ASSERT_GT(count_of(Game::Map::WorldProp::Type::PineTree), 0U)
      << "forest mud must grow pines for this test to mean anything";
  EXPECT_EQ(pines.instance_count(), count_of(Game::Map::WorldProp::Type::PineTree))
      << "every drawn pine is one the simulation routes around, and no more";
  EXPECT_EQ(boulders.instance_count(), count_of(Game::Map::WorldProp::Type::Boulder));
  EXPECT_EQ(dead_trees.instance_count(),
            count_of(Game::Map::WorldProp::Type::DeadTree));

  Game::Map::WorldProp log;
  log.type = Game::Map::WorldProp::Type::DeadTree;
  log.x = 12.0F;
  log.z = 9.0F;
  world_props.push_back(log);
  dead_trees.refresh_world_props(world_props);
  EXPECT_EQ(dead_trees.instance_count(), count_of(Game::Map::WorldProp::Type::DeadTree))
      << "a prop the simulation adds at runtime is drawn";

  terrain.clear();
}

struct FakeScatterInstance {
  QVector4D pos_scale;
};

using FakeChunk = Render::Ground::Scatter::SpatialChunk<FakeScatterInstance>;

auto fake_position(const FakeScatterInstance& instance) -> const QVector4D& {
  return instance.pos_scale;
}

auto make_grid_instances(int side, float spacing) -> std::vector<FakeScatterInstance> {
  std::vector<FakeScatterInstance> instances;
  instances.reserve(static_cast<std::size_t>(side) * static_cast<std::size_t>(side));
  for (int z = 0; z < side; ++z) {
    for (int x = 0; x < side; ++x) {
      instances.push_back({QVector4D(static_cast<float>(x) * spacing,
                                     0.0F,
                                     static_cast<float>(z) * spacing,
                                     1.0F)});
    }
  }
  return instances;
}

TEST(ScatterRuntimeTest, SpatialPartitionGivesEveryChunkAContiguousInstanceSlice) {
  auto instances = make_grid_instances(24, 4.0F);
  const std::size_t total = instances.size();
  std::vector<FakeChunk> chunks;

  Render::Ground::Scatter::rebuild_spatial_partition(instances, chunks, fake_position);

  ASSERT_GT(chunks.size(), 1U) << "a 92-unit grid must span several 24-unit chunks";
  EXPECT_EQ(instances.size(), total) << "partitioning reorders, it must not drop";

  std::size_t expected_first = 0;
  std::size_t counted = 0;
  for (const auto& chunk : chunks) {
    EXPECT_EQ(chunk.first, expected_first)
        << "chunk slices must tile the instance vector without gaps";
    EXPECT_GT(chunk.count, 0U);
    EXPECT_EQ(chunk.accepted.size(), chunk.count);
    EXPECT_EQ(chunk.visible_count, 0U);
    EXPECT_FALSE(chunk.all_accepted);

    for (std::size_t i = 0; i < chunk.count; ++i) {
      const auto& position = instances[chunk.first + i].pos_scale;
      EXPECT_LE((position.toVector3D() - chunk.center).length(), chunk.radius)
          << "the chunk bounding sphere must contain every instance it owns";
    }
    expected_first += chunk.count;
    counted += chunk.count;
  }
  EXPECT_EQ(counted, total);
}

TEST(ScatterRuntimeTest, UnchangedVisibilityLeavesChunkAcceptanceAlone) {
  auto instances = make_grid_instances(12, 4.0F);
  std::vector<FakeChunk> chunks;
  Render::Ground::Scatter::rebuild_spatial_partition(instances, chunks, fake_position);
  ASSERT_FALSE(chunks.empty());

  std::vector<std::uint8_t> flags;
  std::vector<FakeScatterInstance> packed;
  auto reveal_west = [](float world_x, float) {
    return world_x < 24.0F;
  };

  bool any_changed_first_pass = false;
  for (auto& chunk : chunks) {
    any_changed_first_pass |= Render::Ground::Scatter::refresh_chunk_acceptance(
        instances, chunk, fake_position, reveal_west, flags, packed);
  }
  EXPECT_TRUE(any_changed_first_pass)
      << "the first scan must always report a change so the buffers get filled";

  for (auto& chunk : chunks) {
    EXPECT_FALSE(Render::Ground::Scatter::refresh_chunk_acceptance(
        instances, chunk, fake_position, reveal_west, flags, packed))
        << "re-scanning against the same visibility must not request an upload";
  }
}

TEST(ScatterRuntimeTest, RevealingGroundOnlyDirtiesTheChunksItTouches) {
  auto instances = make_grid_instances(12, 6.0F);
  std::vector<FakeChunk> chunks;
  Render::Ground::Scatter::rebuild_spatial_partition(instances, chunks, fake_position);
  ASSERT_GT(chunks.size(), 2U);

  std::vector<std::uint8_t> flags;
  std::vector<FakeScatterInstance> packed;
  auto reveal_west = [](float world_x, float) {
    return world_x < 24.0F;
  };
  auto reveal_more = [](float world_x, float) {
    return world_x < 48.0F;
  };

  for (auto& chunk : chunks) {
    Render::Ground::Scatter::refresh_chunk_acceptance(
        instances, chunk, fake_position, reveal_west, flags, packed);
  }

  std::size_t changed_chunks = 0;
  for (auto& chunk : chunks) {
    if (Render::Ground::Scatter::refresh_chunk_acceptance(
            instances, chunk, fake_position, reveal_more, flags, packed)) {
      ++changed_chunks;
    }
  }

  EXPECT_GT(changed_chunks, 0U) << "widening the reveal must expose more scatter";
  EXPECT_LT(changed_chunks, chunks.size())
      << "chunks outside the newly revealed band must not re-upload";

  std::size_t visible_total = 0;
  for (const auto& chunk : chunks) {
    visible_total += chunk.visible_count;
    if (chunk.center.x() < 24.0F) {
      EXPECT_TRUE(chunk.all_accepted);
    }
  }
  EXPECT_GT(visible_total, 0U);
  EXPECT_LT(visible_total, instances.size());
}

TEST(ScatterRuntimeTest, OnlyLandThatWasJustFoundIsSortedAgain) {
  using Snapshot = Game::Map::VisibilityService::Snapshot;
  using Game::Map::VisibilityState;
  using Render::Ground::Scatter::ScatterMemoryMode;
  constexpr int k_cells = 160;
  const auto set_block =
      [](Snapshot& snapshot, int first, int end, VisibilityState to) {
        for (int z = first; z < end; ++z) {
          for (int x = first; x < end; ++x) {
            snapshot.cells[static_cast<std::size_t>(z * snapshot.width + x)] =
                static_cast<std::uint8_t>(to);
          }
        }
      };
  const auto next_after = [](const Snapshot& before) {
    Snapshot next = before;
    ++next.version;
    return next;
  };
  const auto sync = [](auto& state, const Snapshot& snapshot) {
    return Render::Ground::Scatter::sync_filtered_state(
        state, fake_position, &snapshot, ScatterMemoryMode::Remembered);
  };
  using State =
      Render::Ground::Scatter::FilteredRendererState<FakeScatterInstance, int>;
  const auto fresh_state = [] {
    State state;
    state.instances = make_grid_instances(38, 4.0F);
    state.instance_count = state.instances.size();
    state.instances_dirty = true;
    return state;
  };

  Snapshot first;
  first.version = 1;
  first.initialized = true;
  first.width = first.height = k_cells;
  first.cells.assign(static_cast<std::size_t>(k_cells * k_cells),
                     static_cast<std::uint8_t>(VisibilityState::Unseen));
  set_block(first, 0, 61, VisibilityState::Visible);
  first.stamp_land(nullptr);

  State state = fresh_state();
  const std::uint32_t shown = sync(state, first);
  ASSERT_GT(shown, 0U);
  ASSERT_LT(shown, state.instances.size());

  // An army marches over land it knows: another version, and nothing to do.
  Snapshot marched = next_after(first);
  set_block(marched, 0, 30, VisibilityState::Explored);
  marched.stamp_land(&first);
  EXPECT_EQ(sync(state, marched), shown);
  EXPECT_EQ(state.last_sync_stats.visibility_rebuilds, 0U);
  EXPECT_EQ(state.last_sync_stats.chunks_rescanned, 0U);

  // It finds a small piece of new land: only the chunks near it are gone through, and
  // they come out as they would if everything were done afresh.
  Snapshot found = next_after(marched);
  set_block(found, 100, 108, VisibilityState::Visible);
  found.stamp_land(&marched);
  const std::uint32_t shown_after = sync(state, found);
  EXPECT_GT(shown_after, shown);
  EXPECT_GT(state.last_sync_stats.chunks_rescanned, 0U);
  EXPECT_LE(state.last_sync_stats.chunks_rescanned, 9U);
  EXPECT_LT(state.last_sync_stats.chunks_rescanned, state.spatial_chunks.size() / 3U);

  State afresh = fresh_state();
  EXPECT_EQ(sync(afresh, found), shown_after);
  ASSERT_EQ(afresh.spatial_chunks.size(), state.spatial_chunks.size());
  for (std::size_t i = 0; i < state.spatial_chunks.size(); ++i) {
    EXPECT_EQ(state.spatial_chunks[i].accepted, afresh.spatial_chunks[i].accepted);
  }
}

} // namespace

TEST(StoneGroundFit, ANormalOnALevelFieldPacksAsUprightWithNoTilt) {
  std::vector<float> const heights(16 * 16, 3.0F);
  auto const normal =
      Render::Ground::sample_ground_normal(heights, 16, 16, 1.0F, 7.5F, 4.2F);
  EXPECT_NEAR(normal.x(), 0.0F, 1.0e-5F);
  EXPECT_NEAR(normal.y(), 1.0F, 1.0e-5F);
  EXPECT_NEAR(normal.z(), 0.0F, 1.0e-5F);

  auto const fit = Render::Ground::pack_stone_ground_fit(normal, 0.25F, 2.0F, 0.15F);
  EXPECT_FLOAT_EQ(fit.x(), 0.0F);
  EXPECT_FLOAT_EQ(fit.y(), 0.25F);
  EXPECT_FLOAT_EQ(fit.z(), 0.0F);
  EXPECT_FLOAT_EQ(fit.w(), 0.30F)
      << "sink is authored as a fraction of the render scale";
}

TEST(StoneGroundFit, ASlopeTiltsTheStoneDownhillAndBedsItDeeper) {
  std::vector<float> heights(16 * 16, 0.0F);
  for (int z = 0; z < 16; ++z) {
    for (int x = 0; x < 16; ++x) {
      heights[static_cast<std::size_t>(z * 16 + x)] = static_cast<float>(x) * 0.5F;
    }
  }
  auto const normal =
      Render::Ground::sample_ground_normal(heights, 16, 16, 1.0F, 8.0F, 8.0F);
  EXPECT_LT(normal.x(), -0.3F)
      << "the ground rises with x, so the normal leans back toward -x";
  EXPECT_GT(normal.y(), 0.5F);
  EXPECT_NEAR(normal.z(), 0.0F, 1.0e-4F);

  auto const flat = QVector3D(0.0F, 1.0F, 0.0F);
  float flat_total = 0.0F;
  float slope_total = 0.0F;
  for (std::uint32_t seed = 1U; seed <= 32U; ++seed) {
    std::uint32_t flat_state = seed;
    std::uint32_t slope_state = seed;
    flat_total += Render::Ground::stone_sink_fraction(flat, flat_state);
    slope_total += Render::Ground::stone_sink_fraction(normal, slope_state);
  }
  EXPECT_GT(slope_total, flat_total)
      << "a rock on a hillside has to be sunk further or its downhill lip floats";
  for (std::uint32_t seed = 1U; seed <= 32U; ++seed) {
    std::uint32_t state = seed;
    EXPECT_LE(Render::Ground::stone_sink_fraction(normal, state), 0.34F);
  }
}

TEST(StoneGroundFit, TheGpuInstanceCarriesTheGroundFitToTheStoneShader) {
  Render::GL::StoneInstanceGpu const instance{QVector4D(1.0F, 2.0F, 3.0F, 1.5F),
                                              QVector4D(0.5F, 0.5F, 0.5F, 0.0F)};
  EXPECT_EQ(instance.ground_fit, QVector4D(0.0F, 0.0F, 0.0F, 0.0F))
      << "an instance with no ground fit stands upright on the surface point";
  EXPECT_EQ(sizeof(Render::GL::StoneInstanceGpu), 3U * sizeof(QVector4D));

  const auto root = find_repo_root();
  ASSERT_FALSE(root.empty());
  std::ifstream vert(root / "assets" / "shaders" / "stone_instanced.vert");
  std::string const source((std::istreambuf_iterator<char>(vert)),
                           std::istreambuf_iterator<char>());
  ASSERT_FALSE(source.empty());
  EXPECT_NE(source.find("layout(location = 4) in vec4 a_ground_fit;"),
            std::string::npos)
      << "the executor binds StoneInstanceGpu::ground_fit at instance_scale";
  EXPECT_NE(source.find("align_up_to("), std::string::npos)
      << "stones tilt onto the slope they lie on";
}

TEST(StoneGroundFit, RockFieldsAreNotOneColour) {
  QVector3D const rock_low(0.48F, 0.46F, 0.44F);
  QVector3D const rock_high(0.68F, 0.69F, 0.73F);
  float max_spread = 0.0F;
  QVector3D first;
  for (std::uint32_t seed = 1U; seed <= 64U; ++seed) {
    std::uint32_t state = seed * 7919U;
    auto const color =
        Render::Ground::stone_instance_color(rock_low, rock_high, 0.3F, 0.4F, state);
    EXPECT_GT(color.x(), 0.15F);
    EXPECT_LT(color.x(), 0.80F);
    if (seed == 1U) {
      first = color;
    }
    max_spread = std::max(max_spread, (color - first).length());
  }
  EXPECT_GT(max_spread, 0.08F)
      << "iron stains and lichen greys should split the palette";
}

TEST(ScatterRuntimeTest, HidingAChunkRetainsItsBlockWithoutDrawingStaleInstances) {
  Render::Ground::Scatter::FilteredRendererState<QVector3D, int> state;
  state.instances = {QVector3D{0, 0, 0}};
  state.visible_instances = state.instances;
  state.track_visible_instances = true;
  state.instance_count = 1;
  state.cached_visibility_version = 1;
  auto& chunk = state.spatial_chunks.emplace_back();
  chunk.count = 1;
  chunk.accepted = {1};
  chunk.visible_count = 1;
  chunk.all_accepted = true;
  chunk.block = std::make_unique<Render::GL::InstanceBlock>();
  auto* retained_block = chunk.block.get();

  Game::Map::VisibilityService::Snapshot hidden;
  hidden.initialized = true;
  hidden.version = 2;
  hidden.width = hidden.height = 4;
  hidden.half_width = hidden.half_height = 2;
  hidden.cells.assign(16,
                      static_cast<std::uint8_t>(Game::Map::VisibilityState::Unseen));
  const auto count = Render::Ground::Scatter::sync_filtered_state(
      state, [](const QVector3D& position) { return position; }, &hidden);

  EXPECT_EQ(count, 0U);
  EXPECT_TRUE(state.visible_instances.empty());
  EXPECT_EQ(chunk.visible_count, 0U);
  EXPECT_EQ(chunk.block.get(), retained_block);
  EXPECT_EQ(state.last_sync_stats.buffer_resets, 0U);
}

TEST(ScatterRuntimeTest, OnlyGrassKeepsItsInstancesOnTheGraphicsCard) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 64;
  map_def.grid.height = 64;
  map_def.grid.tile_size = 1.0F;
  map_def.biome.seed = 4242U;
  Game::Map::apply_ground_type_defaults(map_def.biome,
                                        Game::Map::GroundType::SoilRocky);
  map_def.world_props.push_back(
      {.type = Game::Map::WorldProp::Type::PineTree, .x = 20.0F, .z = 20.0F});
  map_def.world_props.push_back(
      {.type = Game::Map::WorldProp::Type::Boulder, .x = 24.0F, .z = 24.0F});

  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);
  auto const* height_map = terrain.get_height_map();
  ASSERT_NE(height_map, nullptr);

  Render::GL::TerrainScatterManager scatter;
  scatter.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  scatter.configure(*height_map,
                    terrain.biome_settings(),
                    terrain.authored_world_props(),
                    terrain.world_props());
  scatter.prepare_instance_blocks();

  std::size_t total_instances = 0;
  for (const auto& layer : scatter.memory()) {
    total_instances += layer.instances;
    const bool grass = layer.species == Render::GL::ScatterSpeciesId::Grass;
    EXPECT_EQ(layer.gpu_reserved_bytes, grass ? layer.cpu_bytes : 0U)
        << Render::GL::scatter_species_name(layer.species)
        << ": grass reserves exactly one slot for each blade, all else is sent with "
           "the "
           "frame it is seen in";
    if (layer.instances > 0) {
      EXPECT_GT(layer.cpu_bytes, 0U) << Render::GL::scatter_species_name(layer.species);
    }
  }
  EXPECT_GT(total_instances, 0U) << "a rocky meadow should scatter something";
}
