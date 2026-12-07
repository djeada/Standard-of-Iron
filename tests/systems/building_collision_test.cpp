#include <cstdint>
#include <gtest/gtest.h>
#include <utility>
#include <vector>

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
    BuildingCollisionRegistry::BuildingSize const size{
        wall ? 2.0F + next() * 60.0F : 1.0F + next() * 9.0F,
        wall ? 1.0F : 1.0F + next() * 9.0F};
    registry.register_building(id, "home", x, z, 0, size);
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

TEST_F(BuildingCollisionRegistryTest, IndexedQueriesAgreeWithAFullScanOfATown) {
  auto& registry = BuildingCollisionRegistry::instance();
  build_dense_town(registry);

  const BuildingFootprintSnapshot indexed = registry.footprint_snapshot();
  ASSERT_TRUE(indexed.grid.covers(indexed.buildings.size(), indexed.obstacles.size()));
  // The same lists with no grid built: every query scans all of them.
  const BuildingFootprintSnapshot scanned{indexed.buildings, indexed.obstacles, {}};
  ASSERT_FALSE(scanned.grid.covers(scanned.buildings.size(), scanned.obstacles.size()));

  int inside = 0;
  int overlapping = 0;
  for (int step_z = 0; step_z <= 170; ++step_z) {
    for (int step_x = 0; step_x <= 170; ++step_x) {
      float const x = -170.0F + static_cast<float>(step_x) * 2.0F;
      float const z = -170.0F + static_cast<float>(step_z) * 2.0F;
      bool const point = scanned.is_point_in_building(x, z);
      ASSERT_EQ(indexed.is_point_in_building(x, z), point) << x << ", " << z;
      ASSERT_EQ(registry.is_point_in_building(x, z), point) << x << ", " << z;
      inside += point ? 1 : 0;
      for (float const radius : {0.0F, 0.6F, 3.5F, 19.0F}) {
        bool const circle = scanned.is_circle_overlapping_building(x, z, radius);
        ASSERT_EQ(indexed.is_circle_overlapping_building(x, z, radius), circle)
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

TEST_F(BuildingCollisionRegistryTest, IndexedQueriesHoldOnFootprintEdges) {
  auto& registry = BuildingCollisionRegistry::instance();
  build_dense_town(registry);
  const BuildingFootprintSnapshot indexed = registry.footprint_snapshot();
  const BuildingFootprintSnapshot scanned{indexed.buildings, indexed.obstacles, {}};

  auto const probe = [&](float x, float z) {
    ASSERT_EQ(indexed.is_point_in_building(x, z), scanned.is_point_in_building(x, z))
        << x << ", " << z;
    ASSERT_EQ(registry.is_point_in_building(x, z), scanned.is_point_in_building(x, z))
        << x << ", " << z;
  };
  for (const auto* list : {&indexed.buildings, &indexed.obstacles}) {
    for (const BuildingFootprint& footprint : *list) {
      float const half_w = footprint.width / 2.0F;
      float const half_d = footprint.depth / 2.0F;
      for (float const sx : {-1.0F, 1.0F}) {
        for (float const sz : {-1.0F, 1.0F}) {
          probe(footprint.center_x + sx * half_w, footprint.center_z + sz * half_d);
          probe(footprint.center_x + sx * (half_w + 0.01F),
                footprint.center_z + sz * (half_d + 0.01F));
        }
      }
    }
  }
}

TEST_F(BuildingCollisionRegistryTest, IndexedQueriesFollowAMovedAndARemovedBuilding) {
  auto& registry = BuildingCollisionRegistry::instance();
  build_dense_town(registry);
  registry.register_building(9001, "home", 400.0F, 400.0F, 0, {4.0F, 4.0F});
  EXPECT_TRUE(registry.is_point_in_building(400.0F, 400.0F));
  EXPECT_FALSE(registry.is_point_in_building(400.0F, 400.0F, 9001));

  registry.update_building_position(9001, 600.0F, -600.0F);
  EXPECT_FALSE(registry.is_point_in_building(400.0F, 400.0F));
  EXPECT_TRUE(registry.is_circle_overlapping_building(603.0F, -600.0F, 1.5F));

  registry.unregister_building(9001);
  EXPECT_FALSE(registry.is_circle_overlapping_building(603.0F, -600.0F, 1.5F));
}

TEST_F(BuildingCollisionRegistryTest, ASnapshotEditedAfterItsGridWasBuiltStillAnswers) {
  auto& registry = BuildingCollisionRegistry::instance();
  registry.register_building(1, "home", 0.0F, 0.0F, 0, {4.0F, 4.0F});
  BuildingFootprintSnapshot snapshot = registry.footprint_snapshot();
  snapshot.buildings.emplace_back(50.0F, 50.0F, 4.0F, 4.0F, 0, 2);

  EXPECT_TRUE(snapshot.is_point_in_building(50.0F, 50.0F))
      << "a list the grid no longer matches is scanned in full";
  snapshot.build_grid();
  EXPECT_TRUE(snapshot.is_point_in_building(50.0F, 50.0F));
  EXPECT_TRUE(snapshot.is_point_in_building(0.0F, 0.0F));
  EXPECT_FALSE(snapshot.is_point_in_building(25.0F, 25.0F));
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
