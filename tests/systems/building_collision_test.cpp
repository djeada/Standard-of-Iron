#include <algorithm>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <utility>
#include <vector>

#include "core/component_structures.h"
#include "systems/building_collision_registry.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"

using namespace Game::Systems;

namespace {
constexpr int k_grid_size = 32;
}

class BuildingCollisionRegistryTest : public ::testing::Test {
protected:
  void SetUp() override {
    BuildingCollisionRegistry::instance().clear();
    NavGrid::initialize(k_grid_size, k_grid_size);
  }

  void TearDown() override { BuildingCollisionRegistry::instance().clear(); }
};

TEST_F(BuildingCollisionRegistryTest, CityLandmarksFollowTheirOwnPlans) {
  Engine::Core::BuildingComponent building;
  building.original_nation_id = NationID::RomanRepublic;
  building.visual_style = "curia_julia";
  auto const senate =
      BuildingCollisionRegistry::describe_building("marketplace", 0, 0, 90, &building);
  EXPECT_NEAR(senate.width, 20.0F, 0.001F);
  EXPECT_NEAR(senate.depth, 18.0F, 0.001F);
  EXPECT_FLOAT_EQ(senate.body_half_z, 10.F);
  EXPECT_TRUE(senate.roof.ridge_along_z);

  building.visual_style = "colosseum_turn_left";
  auto const bay =
      BuildingCollisionRegistry::describe_building("marketplace", 0, 0, 0, &building);
  EXPECT_FLOAT_EQ(bay.body_depth, 14.F);
  auto const& gallery = bay.roof.hangings.front();
  EXPECT_LT(gallery.plan.x + gallery.plan.half_x, -bay.body_half_x);
  EXPECT_GT(gallery.bottom, 2.F);

  building.original_nation_id = NationID::Carthage;
  building.visual_style = "byrsa_palace";
  auto const palace =
      BuildingCollisionRegistry::describe_building("marketplace", 0, 0, 0, &building);
  EXPECT_FLOAT_EQ(palace.body_width, 28.F);
  EXPECT_FLOAT_EQ(palace.body_depth, 20.F);
  EXPECT_FLOAT_EQ(palace.width, palace.body_width);
  EXPECT_GT(palace.roof.crowns.front().top, palace.roof.eave);

  building.visual_style = "admiralty";
  auto const admiralty =
      BuildingCollisionRegistry::describe_building("temple", 0, 0, 90, &building);
  EXPECT_GT(admiralty.roof.crowns.front().top, 10.F);
}

TEST_F(BuildingCollisionRegistryTest, PointInsideBuilding) {
  auto& registry = BuildingCollisionRegistry::instance();

  registry.register_building(1, "barracks", 0.0F, 0.0F, 0);

  EXPECT_TRUE(registry.is_point_in_building(0.0F, 0.0F));
  EXPECT_TRUE(registry.is_point_in_building(1.0F, 1.0F));
  EXPECT_FALSE(registry.is_point_in_building(10.0F, 10.0F));
}

TEST_F(BuildingCollisionRegistryTest, PointOutsideBuilding) {
  auto& registry = BuildingCollisionRegistry::instance();

  registry.register_building(1, "barracks", 0.0F, 0.0F, 0);

  EXPECT_FALSE(registry.is_point_in_building(5.0F, 0.0F));
  EXPECT_FALSE(registry.is_point_in_building(0.0F, 5.0F));
  EXPECT_FALSE(registry.is_point_in_building(-5.0F, 0.0F));
  EXPECT_FALSE(registry.is_point_in_building(0.0F, -5.0F));
}

TEST_F(BuildingCollisionRegistryTest, CircleOverlappingBuilding) {
  auto& registry = BuildingCollisionRegistry::instance();

  registry.register_building(1, "barracks", 0.0F, 0.0F, 0);

  EXPECT_TRUE(registry.is_circle_overlapping_building(0.0F, 0.0F, 0.5F));

  EXPECT_TRUE(registry.is_circle_overlapping_building(1.0F, 1.0F, 0.5F));

  EXPECT_TRUE(registry.is_circle_overlapping_building(2.5F, 0.0F, 1.0F));
}

TEST_F(BuildingCollisionRegistryTest, CircleNotOverlappingBuilding) {
  auto& registry = BuildingCollisionRegistry::instance();

  registry.register_building(1, "barracks", 0.0F, 0.0F, 0);

  EXPECT_FALSE(registry.is_circle_overlapping_building(10.0F, 0.0F, 0.5F));
  EXPECT_FALSE(registry.is_circle_overlapping_building(0.0F, 10.0F, 0.5F));

  EXPECT_FALSE(registry.is_circle_overlapping_building(5.0F, 0.0F, 0.5F));
}

TEST_F(BuildingCollisionRegistryTest, CircleTouchingBuildingEdge) {
  auto& registry = BuildingCollisionRegistry::instance();

  registry.register_building(1, "barracks", 0.0F, 0.0F, 0);

  EXPECT_TRUE(registry.is_circle_overlapping_building(2.0F, 0.0F, 0.5F));

  EXPECT_TRUE(registry.is_circle_overlapping_building(3.0F, 0.0F, 1.0F));
}

TEST_F(BuildingCollisionRegistryTest, LargeUnitRadiusPreventedFromClipping) {
  auto& registry = BuildingCollisionRegistry::instance();

  registry.register_building(1, "barracks", 0.0F, 0.0F, 0);

  float const large_radius = 2.0F;

  EXPECT_TRUE(registry.is_circle_overlapping_building(3.5F, 0.0F, large_radius));

  EXPECT_TRUE(registry.is_circle_overlapping_building(0.0F, 3.5F, large_radius));

  EXPECT_FALSE(registry.is_circle_overlapping_building(5.0F, 0.0F, large_radius));
}

TEST_F(BuildingCollisionRegistryTest, IgnoreEntityId) {
  auto& registry = BuildingCollisionRegistry::instance();

  registry.register_building(1, "barracks", 0.0F, 0.0F, 0);
  registry.register_building(2, "barracks", 10.0F, 10.0F, 0);

  EXPECT_TRUE(registry.is_circle_overlapping_building(0.0F, 0.0F, 0.5F, 0));

  EXPECT_FALSE(registry.is_circle_overlapping_building(0.0F, 0.0F, 0.5F, 1));

  EXPECT_TRUE(registry.is_circle_overlapping_building(10.0F, 10.0F, 0.5F, 1));
}

TEST_F(BuildingCollisionRegistryTest, MultipleBuildings) {
  auto& registry = BuildingCollisionRegistry::instance();

  registry.register_building(1, "barracks", 0.0F, 0.0F, 0);
  registry.register_building(2, "barracks", 10.0F, 0.0F, 0);

  EXPECT_TRUE(registry.is_circle_overlapping_building(0.0F, 0.0F, 0.5F));
  EXPECT_TRUE(registry.is_circle_overlapping_building(10.0F, 0.0F, 0.5F));

  EXPECT_FALSE(registry.is_circle_overlapping_building(5.0F, 0.0F, 0.5F));
}

TEST_F(BuildingCollisionRegistryTest, TheViaSacraStaysOpenBetweenThePiers) {
  Engine::Core::BuildingComponent lot;
  lot.original_nation_id = NationID::RomanRepublic;
  lot.visual_style = "triumphal_arch";
  auto& registry = BuildingCollisionRegistry::instance();
  registry.register_building(1, "marketplace", 0.0F, 0.0F, 1, 57.0F, &lot);
  auto const body = body_box_of(*registry.find_building(1));
  auto* pathfinder = NavGrid::get_pathfinder();
  pathfinder->update_navigation_grid();
  auto const open = [&](float x, float z) {
    auto const point = body.world({.x = x, .z = z});
    auto const cell = NavGrid::world_to_grid(point.x, point.z);
    return pathfinder->is_walkable(cell.x, cell.y);
  };
  for (int step = -7; step <= 7; ++step) {
    EXPECT_TRUE(open(0.0F, static_cast<float>(step)));
  }
  EXPECT_FALSE(open(-3.6F, 0.0F));
  EXPECT_FALSE(open(3.6F, 0.0F));
}

TEST_F(BuildingCollisionRegistryTest, GridPaddingAccountsForUnitRadius) {
  auto& registry = BuildingCollisionRegistry::instance();

  registry.register_building(1, "barracks", 0.0F, 0.0F, 0);

  EXPECT_GE(BuildingCollisionRegistry::get_grid_padding(), 1.0F);

  const auto& buildings = registry.get_all_buildings();
  ASSERT_EQ(buildings.size(), 1);

  auto* pathfinder = NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  const auto west = NavGrid::world_to_grid(-2.5F, 0.0F);
  const auto east = NavGrid::world_to_grid(2.5F, 0.0F);
  EXPECT_FALSE(pathfinder->is_walkable(west.x, west.y));
  EXPECT_FALSE(pathfinder->is_walkable(east.x, east.y));
}

TEST_F(BuildingCollisionRegistryTest, UnitWithLargeRadiusCloseToBuilding) {
  auto& registry = BuildingCollisionRegistry::instance();

  registry.register_building(1, "barracks", 0.0F, 0.0F, 0);

  float const unit_radius = 1.0F;

  EXPECT_TRUE(registry.is_circle_overlapping_building(3.0F, 0.0F, unit_radius));

  EXPECT_TRUE(registry.is_circle_overlapping_building(3.5F, 0.0F, unit_radius));

  EXPECT_FALSE(registry.is_circle_overlapping_building(3.7F, 0.0F, unit_radius));
}

TEST_F(BuildingCollisionRegistryTest, HomeUsesScaledFootprint) {
  const auto size = BuildingCollisionRegistry::get_building_size("home");

  EXPECT_FLOAT_EQ(size.width, 4.3F);
  EXPECT_FLOAT_EQ(size.depth, 4.4F);
}

TEST_F(BuildingCollisionRegistryTest, FootprintsCoverTheDrawnMesh) {
  struct Drawn {
    const char* type;
    float width;
    float depth;
  };

  for (const auto& drawn : {Drawn{"home", 4.25F, 4.36F},
                            Drawn{"marketplace", 5.46F, 5.46F},
                            Drawn{"temple", 8.22F, 6.06F}}) {
    const auto size = BuildingCollisionRegistry::get_building_size(drawn.type);
    EXPECT_GE(size.width, drawn.width) << drawn.type;
    EXPECT_GE(size.depth, drawn.depth) << drawn.type;
  }
}

TEST_F(BuildingCollisionRegistryTest, AQuarterTurnSwapsFootprintAxes) {
  const auto size = BuildingCollisionRegistry::get_building_size("temple");
  const auto turned = BuildingCollisionRegistry::axis_aligned_size(size, 90.0F);

  EXPECT_NEAR(turned.width, size.depth, 1.0e-4F);
  EXPECT_NEAR(turned.depth, size.width, 1.0e-4F);
}

TEST_F(BuildingCollisionRegistryTest, ARotatedBuildingBlocksItsCorners) {
  const auto size = BuildingCollisionRegistry::get_building_size("temple");
  const auto leaning = BuildingCollisionRegistry::axis_aligned_size(size, 30.0F);

  EXPECT_GT(leaning.width, size.width * 0.5F);
  EXPECT_GT(leaning.depth, size.depth);
}

TEST_F(BuildingCollisionRegistryTest, ARotatedTempleBlocksWhereItIsDrawn) {
  auto& registry = BuildingCollisionRegistry::instance();

  registry.register_building(1, "temple", 0.0F, 0.0F, 0, 90.0F);

  EXPECT_TRUE(registry.is_circle_overlapping_building(0.0F, 3.8F, 0.1F));
  EXPECT_FALSE(registry.is_circle_overlapping_building(0.0F, 4.4F, 0.1F));
}

namespace {

// A few hundred footprints of mixed sizes, some long and thin like a wall run,
// laid out by a fixed recurrence so every run sees the same town.
void build_dense_town(BuildingCollisionRegistry& registry) {
  std::uint32_t state = 0x1683U;
  auto const next = [&state]() {
    state = state * 1664525U + 1013904223U;
    return static_cast<float>(state >> 8U) / static_cast<float>(1U << 24U);
  };
  for (Engine::Core::EntityID id = 1; id <= 400; ++id) {
    float const x = (next() - 0.5F) * 300.0F;
    float const z = (next() - 0.5F) * 300.0F;
    bool const wall = id % 23 == 0;
    float const width = wall ? 2.0F + next() * 60.0F : 1.0F + next() * 9.0F;
    float const depth = wall ? 1.0F : 1.0F + next() * 9.0F;
    registry.register_footprint({x, z, width, depth, 0, id});
  }
  std::vector<BuildingFootprint> obstacles;
  for (int i = 0; i < 40; ++i) {
    obstacles.emplace_back((next() - 0.5F) * 320.0F,
                           (next() - 0.5F) * 320.0F,
                           1.0F + next() * 12.0F,
                           1.0F + next() * 12.0F,
                           0,
                           0);
  }
  registry.set_authored_obstacles(std::move(obstacles));
}

} // namespace

namespace {

// Whether anything built or authored lies that close, asked of every one of them.
auto scan_finds(const BuildingCollisionRegistry& registry,
                float x,
                float z,
                float radius) -> bool {
  auto const near = [&](const BuildingFootprint& footprint) {
    float const beside_x =
        std::max(std::abs(x - footprint.center_x) - footprint.width * 0.5F, 0.0F);
    float const beside_z =
        std::max(std::abs(z - footprint.center_z) - footprint.depth * 0.5F, 0.0F);
    return std::hypot(beside_x, beside_z) <= radius;
  };
  auto const& buildings = registry.get_all_buildings();
  auto const& obstacles = registry.authored_obstacles();
  return std::any_of(buildings.begin(), buildings.end(), near) ||
         std::any_of(obstacles.begin(), obstacles.end(), near);
}

} // namespace

TEST_F(BuildingCollisionRegistryTest, QueriesAgreeWithAFullScanOfATown) {
  auto& registry = BuildingCollisionRegistry::instance();
  build_dense_town(registry);
  const BuildingFootprintSnapshot snapshot = registry.footprint_snapshot();

  int inside = 0;
  int overlapping = 0;
  for (int step_z = 0; step_z <= 170; ++step_z) {
    for (int step_x = 0; step_x <= 170; ++step_x) {
      float const x = -170.0F + static_cast<float>(step_x) * 2.0F;
      float const z = -170.0F + static_cast<float>(step_z) * 2.0F;
      bool const point = scan_finds(registry, x, z, 0.0F);
      ASSERT_EQ(snapshot.is_point_in_building(x, z), point) << x << ", " << z;
      ASSERT_EQ(registry.is_point_in_building(x, z), point) << x << ", " << z;
      inside += point ? 1 : 0;
      for (float const radius : {0.6F, 3.5F, 19.0F}) {
        bool const circle = scan_finds(registry, x, z, radius);
        ASSERT_EQ(snapshot.is_circle_overlapping_building(x, z, radius), circle)
            << x << ", " << z << " r " << radius;
        ASSERT_EQ(registry.is_circle_overlapping_building(x, z, radius), circle)
            << x << ", " << z << " r " << radius;
        overlapping += circle ? 1 : 0;
      }
    }
  }
  EXPECT_GT(inside, 500) << "the sweep has to land inside footprints to mean anything";
  EXPECT_GT(overlapping, inside);
}

TEST_F(BuildingCollisionRegistryTest, QueriesHoldAtTheCornersOfEveryFootprint) {
  auto& registry = BuildingCollisionRegistry::instance();
  build_dense_town(registry);
  const BuildingFootprintSnapshot snapshot = registry.footprint_snapshot();

  auto const probe = [&](float x, float z) {
    bool const expected = scan_finds(registry, x, z, 0.0F);
    ASSERT_EQ(snapshot.is_point_in_building(x, z), expected) << x << ", " << z;
    ASSERT_EQ(registry.is_point_in_building(x, z), expected) << x << ", " << z;
  };
  for (const auto* list :
       {&registry.get_all_buildings(), &registry.authored_obstacles()}) {
    for (const BuildingFootprint& footprint : *list) {
      float const half_w = footprint.width / 2.0F;
      float const half_d = footprint.depth / 2.0F;
      for (float const sx : {-1.0F, 1.0F}) {
        for (float const sz : {-1.0F, 1.0F}) {
          probe(footprint.center_x + sx * (half_w - 0.01F),
                footprint.center_z + sz * (half_d - 0.01F));
          probe(footprint.center_x + sx * (half_w + 0.01F),
                footprint.center_z + sz * (half_d + 0.01F));
        }
      }
    }
  }
}

TEST_F(BuildingCollisionRegistryTest, QueriesFollowAMovedAndARemovedBuilding) {
  auto& registry = BuildingCollisionRegistry::instance();
  build_dense_town(registry);
  registry.register_footprint({400.0F, 400.0F, 4.0F, 4.0F, 0, 9001});
  EXPECT_TRUE(registry.is_point_in_building(400.0F, 400.0F));
  EXPECT_FALSE(registry.is_point_in_building(400.0F, 400.0F, 9001));

  registry.update_building_position(9001, 600.0F, -600.0F);
  EXPECT_FALSE(registry.is_point_in_building(400.0F, 400.0F));
  EXPECT_TRUE(registry.is_circle_overlapping_building(603.0F, -600.0F, 1.5F));

  registry.unregister_building(9001);
  EXPECT_FALSE(registry.is_circle_overlapping_building(603.0F, -600.0F, 1.5F));
}

// The map says where buildings will stand before they do. Until then nothing may be put
// on that ground, but there is no wall for anybody to walk into.
TEST_F(BuildingCollisionRegistryTest, AnAuthoredObstacleKeepsTheGroundButIsNoBody) {
  auto& registry = BuildingCollisionRegistry::instance();
  registry.set_authored_obstacles({BuildingFootprint(0.0F, 0.0F, 4.0F, 4.0F, 0, 0)});
  EXPECT_TRUE(registry.is_point_in_building(1.0F, 1.0F));
  EXPECT_TRUE(registry.solid_bodies().boxes().empty());

  registry.register_building(1, "home", 0.0F, 0.0F, 1);
  EXPECT_EQ(registry.solid_bodies().boxes().size(), 1U);
  registry.clear_authored_obstacles();
  EXPECT_EQ(registry.solid_bodies().boxes().size(), 1U);
}

TEST_F(BuildingCollisionRegistryTest, ASepulcherShrineIsSolidOnlyAtItsAltar) {
  auto& registry = BuildingCollisionRegistry::instance();
  registry.register_building(7, "barracks", 0.0F, 0.0F, 0);
  float const hall = registry.find_building(7)->body_width;

  registry.set_barracks_guise(7, true, 0.0F);
  EXPECT_LT(registry.find_building(7)->body_width, 1.5F);
  EXPECT_LT(registry.find_building(7)->body_depth, 1.5F);

  registry.set_barracks_guise(7, false, 0.0F);
  EXPECT_FLOAT_EQ(registry.find_building(7)->body_width, hall);
}
