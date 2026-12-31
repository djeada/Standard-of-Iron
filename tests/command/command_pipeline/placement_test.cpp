#include <cmath>
#include <tuple>
#include <vector>

#include "game/command/command_validator.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/systems/builder_product_types.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/economy/production_service.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/owner_queries.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/resource_types.h"
#include "game/systems/structure_placement_service.h"
#include "game/systems/wall_plan_service.h"
#include "game/units/factory.h"
#include "tests/command/command_pipeline/match.h"

namespace TestSupport::Commands {

auto bare_biome() -> Game::Map::BiomeSettings {
  Game::Map::BiomeSettings biome;
  biome.procedural_trees_enabled = false;
  biome.procedural_boulders_enabled = false;
  biome.procedural_iron_ore_enabled = false;
  return biome;
}

TEST(CommandPipelineTest, PlaceBuildingRefusesAUnitTypeThatIsNotAStructure) {
  Match match;
  match.session.economy().add(1, Game::Systems::ResourceType::Wood, 500);
  const auto before =
      match.session.world().collect_entities_with<Engine::Core::UnitComponent>().size();

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::PlaceBuilding{.building_type = "archer",
                                   .position = QVector3D(3.0F, 0.0F, 3.0F)});
  drain(match);

  EXPECT_EQ(
      match.session.world().collect_entities_with<Engine::Core::UnitComponent>().size(),
      before);
  EXPECT_EQ(Game::Systems::StructurePlacementService::ruling(
                match.session.world(), 1, "archer", QVector3D(3.0F, 0.0F, 3.0F)),
            Game::Systems::PlacementRuling::UnknownStructure);
}

TEST(CommandPipelineTest, TwoHomesCannotBeRaisedOnTopOfEachOther) {
  Match match;
  auto& collision = match.session.building_collision();
  const auto footprint =
      Game::Systems::BuildingCollisionRegistry::get_building_size(std::string("home"));
  collision.register_building(
      match.spawn(1, 20.0F, 20.0F), std::string("home"), 20.0F, 20.0F, 1);

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 20.0F, 20.0F),
            Game::Systems::GroundVerdict::Occupied);

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(),
                                         "home",
                                         20.0F + footprint.width + 3.0F,
                                         20.0F + footprint.depth + 3.0F),
            Game::Systems::GroundVerdict::Clear)
      << "a home clear of its neighbour's footprint is a legal site";
}

TEST(CommandPipelineTest, AWoodcutterDoesNotReserveGroundForABuilding) {
  Match match;
  auto [woodcutter, cutting] = spawn_builder(match, 1);
  static_cast<void>(woodcutter);
  cutting->product_type = std::string(Game::Systems::k_builder_product_cut_tree);
  cutting->has_construction_site = true;
  cutting->construction_site_x = 10.0F;
  cutting->construction_site_z = 10.0F;
  cutting->has_task_target = true;
  cutting->task_target_id = 77U;

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 10.0F, 10.0F),
            Game::Systems::GroundVerdict::Clear)
      << "a worker cutting a tree is not a building site standing in the way";

  auto [mason, raising] = spawn_builder(match, 1);
  static_cast<void>(mason);
  raising->product_type = std::string("home");
  raising->has_construction_site = true;
  raising->construction_site_x = 30.0F;
  raising->construction_site_z = 30.0F;

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 32.0F, 30.0F),
            Game::Systems::GroundVerdict::Occupied)
      << "a home already going up next door still holds its ground";
}

TEST(CommandPipelineTest, NothingIsBuiltOnTheRiver) {
  Match match;
  match.session.terrain().restore_from_serialized(
      64,
      64,
      1.0F,
      std::vector<float>(64U * 64U, 0.0F),
      std::vector<Game::Map::TerrainType>(64U * 64U, Game::Map::TerrainType::Flat),
      {Game::Map::RiverSegment{
          QVector3D(-30.0F, 0.0F, 0.0F), QVector3D(30.0F, 0.0F, 0.0F), 8.0F}},
      {},
      {},
      bare_biome());

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 0.0F, 0.0F),
            Game::Systems::GroundVerdict::Water)
      << "the middle of a river is not a building site";

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 0.0F, 22.0F),
            Game::Systems::GroundVerdict::Clear)
      << "dry ground well back from the bank still is";
}

TEST(CommandPipelineTest, NothingIsRaisedOnTheFlankOfAHill) {
  Match match;

  constexpr int k_side = 64;
  std::vector<float> heights(static_cast<std::size_t>(k_side) * k_side, 0.0F);
  for (int gz = 0; gz < k_side; ++gz) {
    for (int gx = 0; gx < k_side; ++gx) {

      const float world_x = static_cast<float>(gx) - (k_side * 0.5F - 0.5F);
      const float world_z = static_cast<float>(gz) - (k_side * 0.5F - 0.5F);
      const float distance = std::hypot(world_x - 12.0F, world_z - 12.0F);
      heights[static_cast<std::size_t>(gz * k_side + gx)] =
          std::max(0.0F, 4.0F - (distance * 0.4F));
    }
  }

  match.session.terrain().restore_from_serialized(
      k_side,
      k_side,
      1.0F,
      heights,
      std::vector<Game::Map::TerrainType>(static_cast<std::size_t>(k_side) * k_side,
                                          Game::Map::TerrainType::Flat),
      {},
      {},
      {},
      bare_biome());

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 6.0F, 6.0F),
            Game::Systems::GroundVerdict::Uneven)
      << "the flank of a hill is not a building site";

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", -20.0F, -20.0F),
            Game::Systems::GroundVerdict::Clear)
      << "the flat ground away from it still is";
}

TEST(CommandPipelineTest, NothingIsRaisedOnTopOfATree) {
  Match match;
  auto& terrain = match.session.terrain();
  terrain.restore_from_serialized(
      64,
      64,
      1.0F,
      std::vector<float>(64U * 64U, 0.0F),
      std::vector<Game::Map::TerrainType>(64U * 64U, Game::Map::TerrainType::Flat),
      {},
      {},
      {},
      bare_biome());
  Game::Map::WorldProp tree;
  tree.type = Game::Map::WorldProp::Type::PineTree;
  tree.scale = 1.0F;
  terrain.add_world_prop_at_world(tree, 10.0F, 10.0F);
  Game::Map::WorldProp boulder;
  boulder.type = Game::Map::WorldProp::Type::Boulder;
  boulder.scale = 1.0F;
  terrain.add_world_prop_at_world(boulder, -10.0F, -10.0F);

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 10.0F, 10.0F),
            Game::Systems::GroundVerdict::Impassable)
      << "a tree is not felled to make room for a home";
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", -10.0F, -10.0F),
            Game::Systems::GroundVerdict::Impassable)
      << "a boulder is in the way just the same";
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 10.0F, -10.0F),
            Game::Systems::GroundVerdict::Clear);
}

TEST(CommandPipelineTest, AFarmIsKeptOffByTreesUnderItNotByTreesAtItsCorners) {
  Match match;
  auto& terrain = match.session.terrain();
  terrain.restore_from_serialized(
      96,
      96,
      1.0F,
      std::vector<float>(96U * 96U, 0.0F),
      std::vector<Game::Map::TerrainType>(96U * 96U, Game::Map::TerrainType::Flat),
      {},
      {},
      {},
      bare_biome());

  Game::Map::WorldProp tree;
  tree.type = Game::Map::WorldProp::Type::PineTree;
  tree.scale = 1.0F;
  terrain.add_world_prop_at_world(tree, 8.6F, 8.6F);

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "farm", 0.0F, 0.0F),
            Game::Systems::GroundVerdict::Clear)
      << "a tree beyond the corner of the field refused the farm";
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "farm", 4.0F, 4.0F),
            Game::Systems::GroundVerdict::Impassable)
      << "a tree inside the field did not refuse the farm";

  EXPECT_EQ(
      Game::Systems::assess_ground(match.session.world(), "farm", 0.0F, 0.0F, 0, 10.0F),
      Game::Systems::GroundVerdict::Clear);

  auto const site = Game::Systems::find_clear_site(
      match.session.world(), "farm", QVector3D(4.0F, 0.0F, 4.0F), 8.0F);
  ASSERT_TRUE(site.has_value()) << "no legal field within 8 m of a refused spot";
  EXPECT_EQ(
      Game::Systems::assess_ground(match.session.world(), "farm", site->x(), site->z()),
      Game::Systems::GroundVerdict::Clear);
}

TEST(CommandPipelineTest, ABuildingMayNotCloseThePassItStandsIn) {
  Match match;

  // A mountain ridge across the whole map with one gap in it, so the fields on
  // either side meet only through the gap.
  constexpr int k_side = 96;
  const auto terrain = [&](const auto& mountain) {
    std::vector<Game::Map::TerrainType> types(static_cast<std::size_t>(k_side) * k_side,
                                              Game::Map::TerrainType::Flat);
    for (int gz = 0; gz < k_side; ++gz) {
      for (int gx = 0; gx < k_side; ++gx) {
        const float world_x = static_cast<float>(gx) - (k_side * 0.5F - 0.5F);
        const float world_z = static_cast<float>(gz) - (k_side * 0.5F - 0.5F);
        if (mountain(world_x, world_z)) {
          types[static_cast<std::size_t>(gz * k_side + gx)] =
              Game::Map::TerrainType::Mountain;
        }
      }
    }
    match.session.terrain().restore_from_serialized(
        k_side,
        k_side,
        1.0F,
        std::vector<float>(static_cast<std::size_t>(k_side) * k_side, 0.0F),
        types,
        {},
        {},
        {},
        bare_biome());
    Game::Systems::NavGrid::initialize(k_side, k_side);
  };
  const auto ridge_with_gap = [&](float gap_half_width) {
    terrain([gap_half_width](float x, float z) {
      return std::abs(z) <= 6.0F && std::abs(x) > gap_half_width;
    });
  };

  ridge_with_gap(3.0F);
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 0.0F, 0.0F),
            Game::Systems::GroundVerdict::BlocksPassage)
      << "a home filling the only gap in the ridge was allowed to seal it";
  EXPECT_EQ(Game::Systems::StructurePlacementService::ruling_for(
                Game::Systems::GroundVerdict::BlocksPassage),
            Game::Systems::PlacementRuling::BlocksPassage);
  EXPECT_NE(
      Game::Systems::assess_ground(match.session.world(), "wall_segment", 0.0F, 0.0F),
      Game::Systems::GroundVerdict::BlocksPassage)
      << "closing a pass is what a wall is for";
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 0.0F, 20.0F),
            Game::Systems::GroundVerdict::Clear)
      << "open field beyond the ridge is still fine to build on";

  ridge_with_gap(6.0F);
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", -3.0F, 0.0F),
            Game::Systems::GroundVerdict::Clear)
      << "a home against one side of a wider gap leaves a lane and should stand";

  // A small walled yard opening south; closing its mouth strands nothing.
  terrain([](float x, float z) {
    const bool in_wall = std::abs(x) <= 9.0F && z >= -3.0F && z <= 15.0F;
    const bool in_yard = std::abs(x) <= 3.0F && z <= 12.0F;
    return in_wall && !in_yard;
  });
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 0.0F, -1.0F),
            Game::Systems::GroundVerdict::Clear)
      << "a home may close off a small yard; only open country counts as a pass";
}

TEST(CommandPipelineTest, HillSlopesRefuseBuildingsButTheCrownDoesNot) {
  Match match;

  constexpr int k_side = 64;
  const auto index = [](int gx, int gz) {
    return static_cast<std::size_t>(gz * k_side + gx);
  };
  std::vector<float> heights(static_cast<std::size_t>(k_side) * k_side, 0.0F);
  std::vector<Game::Map::TerrainType> types(heights.size(),
                                            Game::Map::TerrainType::Flat);
  Game::Map::HillNavigation hills;
  hills.walkable.assign(heights.size(), 1U);
  hills.entrances.assign(heights.size(), 0U);
  constexpr int k_centre = k_side / 2;
  for (int gz = 0; gz < k_side; ++gz) {
    for (int gx = 0; gx < k_side; ++gx) {
      const int ring = std::max(std::abs(gx - k_centre), std::abs(gz - k_centre));
      if (ring > 12) {
        continue;
      }
      types[index(gx, gz)] = Game::Map::TerrainType::Hill;
      heights[index(gx, gz)] = 3.0F;

      hills.walkable[index(gx, gz)] = ring <= 8 ? 1U : 0U;
    }
  }
  match.session.terrain().restore_from_serialized(k_side,
                                                  k_side,
                                                  1.0F,
                                                  heights,
                                                  types,
                                                  {},
                                                  {},
                                                  {},
                                                  bare_biome(),
                                                  {},
                                                  {},
                                                  {},
                                                  hills);

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 0.0F, 0.0F),
            Game::Systems::GroundVerdict::Clear)
      << "the level crown of a hill is a building site";
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 10.0F, 0.0F),
            Game::Systems::GroundVerdict::Uneven)
      << "its slope is not, however level the heights look";
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 24.0F, 24.0F),
            Game::Systems::GroundVerdict::Clear);
}

TEST(CommandPipelineTest, PlacementRulingHonoursTheFacing) {
  Match match;
  auto& collision = match.session.building_collision();
  const auto footprint = Game::Systems::BuildingCollisionRegistry::get_building_size(
      std::string("temple"));
  ASSERT_GT(footprint.width, footprint.depth + 1.0F)
      << "this test needs an oblong footprint to tell the facings apart";

  const float wall_z = 20.0F + (footprint.depth * 0.5F) + 1.5F;
  collision.register_building(match.spawn(1, 20.0F, wall_z),
                              std::string("wall_segment"),
                              20.0F,
                              wall_z,
                              1,
                              0.0F);

  EXPECT_EQ(Game::Systems::StructurePlacementService::ground_ruling(
                match.session.world(), "temple", 20.0F, 20.0F, 0.0F),
            Game::Systems::PlacementRuling::Ok)
      << "facing along x the short side stays clear of the wall";
  EXPECT_EQ(Game::Systems::StructurePlacementService::ground_ruling(
                match.session.world(), "temple", 20.0F, 20.0F, 90.0F),
            Game::Systems::PlacementRuling::BlockedByStructure)
      << "turned a quarter, the long side runs into it";
}

} // namespace TestSupport::Commands
