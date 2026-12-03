#include <gtest/gtest.h>

#include "game/map/terrain_topology_audit.h"

TEST(TerrainTopologyAuditTest, AcceptsConnectedRoutesBoundaryWaterAndDefendedHill) {
  Game::Map::MapDefinition map;
  map.grid = {.width = 101, .height = 101, .tile_size = 1.0F};
  map.roads = {{{-50, 0, 0}, {0, 0, 0}, 3.0F}, {{0, 0, 0}, {50, 0, 20}, 3.0F}};
  map.rivers = {{{-50, 0, -20}, {0, 0, -18}, 4.0F}, {{0, 0, -18}, {50, 0, -10}, 4.0F}};
  Game::Map::TerrainFeature hill;
  hill.type = Game::Map::TerrainType::Hill;
  hill.width = 24.0F;
  hill.depth = 18.0F;
  hill.entrances = {{-12, 0, 0}, {12, 0, 0}};
  map.terrain.push_back(hill);

  const auto audit = Game::Map::audit_terrain_topology(map);
  EXPECT_TRUE(audit.passed()) << audit.issues.join("; ").toStdString();
  EXPECT_EQ(audit.road_components, 1);
  EXPECT_EQ(audit.invalid_river_endpoints, 0);
  EXPECT_EQ(audit.hills_without_two_approaches, 0);
}

TEST(TerrainTopologyAuditTest, RejectsPatchworkRoutesAndInteriorWaterEnds) {
  Game::Map::MapDefinition map;
  map.grid = {.width = 101, .height = 101, .tile_size = 1.0F};
  map.roads = {{{-40, 0, -20}, {-20, 0, -20}, 3.0F}, {{20, 0, 20}, {40, 0, 20}, 3.0F}};
  map.rivers = {{{-10, 0, 0}, {10, 0, 0}, 4.0F}};

  const auto audit = Game::Map::audit_terrain_topology(map);
  EXPECT_FALSE(audit.passed());
  EXPECT_EQ(audit.road_components, 2);
  EXPECT_EQ(audit.invalid_river_endpoints, 2);
}

TEST(TerrainTopologyAuditTest, AcceptsLakeShoreEndpointButRejectsSubmergedEndpoint) {
  Game::Map::MapDefinition map;
  map.grid = {.width = 101, .height = 101, .tile_size = 1.0F};
  map.lakes = {{{0, 0, 0}, 30.0F, 20.0F}};
  map.rivers = {{{-50, 0, 0}, {-15, 0, 0}, 3.0F}};

  auto audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.invalid_river_endpoints, 0);

  map.rivers[0].end = {0, 0, 0};
  audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.invalid_river_endpoints, 1);
}

TEST(TerrainTopologyAuditTest, AcceptsTributaryEndingAtReceivingRiverbank) {
  Game::Map::MapDefinition map;
  map.grid = {.width = 101, .height = 101, .tile_size = 1.0F};
  map.rivers = {
      {{-50, 0, 0}, {50, 0, 0}, 10.0F},
      {{0, 0, 50}, {0, 0, 5}, 4.0F},
  };

  const auto audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.river_components, 1);
  EXPECT_EQ(audit.invalid_river_endpoints, 0);
}

namespace {

auto open_map() -> Game::Map::MapDefinition {
  Game::Map::MapDefinition map;
  map.grid = {.width = 101, .height = 101, .tile_size = 1.0F};
  return map;
}

auto building_at(Game::Units::SpawnType type,
                 float x,
                 float z) -> Game::Map::StructureEntry {
  Game::Map::StructureEntry entry;
  entry.type = type;
  entry.geometry = Game::Map::PointStructureGeometry{{x, 0.0F, z}};
  return entry;
}

} // namespace

TEST(TerrainTopologyAuditTest, ARoadThatStopsInAFieldLeadsNowhere) {
  auto map = open_map();
  map.roads = {{{-50, 0, 0}, {0, 0, 0}, 3.0F}};

  auto audit = Game::Map::audit_terrain_topology(map);
  EXPECT_FALSE(audit.passed());
  EXPECT_EQ(audit.dead_road_ends, 1)
      << "the end at the map edge is fine, the other is not";
  ASSERT_EQ(audit.findings.size(), 1U);
  EXPECT_NEAR(audit.findings.front().position.x(), 0.0F, 0.01F);

  map.structures = {building_at(Game::Units::SpawnType::Home, 5.0F, 0.0F)};
  audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.dead_road_ends, 0)
      << "a road may end at the door of the house it serves";

  map.structures = {building_at(Game::Units::SpawnType::WallSegment, 1.0F, 0.0F)};
  audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.dead_road_ends, 1) << "a stretch of wall is not somewhere to go";
}

TEST(TerrainTopologyAuditTest, StripsOfPavingLaidSideBySideMakeASquare) {
  auto map = open_map();
  map.roads = {
      {{-50, 0, 0}, {-20, 0, 0}, 3.0F},
      {{-20, 0, -8}, {10, 0, -8}, 10.0F},
      {{-20, 0, 0}, {10, 0, 0}, 10.0F},
      {{-20, 0, 8}, {10, 0, 8}, 10.0F},
  };

  const auto audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.dead_road_ends, 0) << audit.details.join("; ").toStdString();
}

TEST(TerrainTopologyAuditTest, ARingRoadHasNoEnds) {
  auto map = open_map();
  map.roads = {{{-20, 0, -20}, {20, 0, -20}, 4.0F},
               {{20, 0, -20}, {20, 0, 20}, 4.0F},
               {{20, 0, 20}, {-20, 0, 20}, 4.0F},
               {{-20, 0, 20}, {-20, 0, -20}, 4.0F},
               {{-50, 0, 0}, {-20, 0, 0}, 4.0F}};

  const auto audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.dead_road_ends, 0) << audit.details.join("; ").toStdString();
}

TEST(TerrainTopologyAuditTest, ABroadRiverDrawnInShortReachesStillEndsInland) {
  auto map = open_map();
  // A 24 m river in 8 m pieces: the piece before the last lies within a
  // bank's width of the river's end, which used to count as a join.
  for (int x = -50; x < 10; x += 8) {
    map.rivers.push_back(
        {{static_cast<float>(x), 0, 0}, {static_cast<float>(x + 8), 0, 0}, 24.0F});
  }

  const auto audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.invalid_river_endpoints, 1);
}

TEST(TerrainTopologyAuditTest, AFountainPondNeitherFeedsNorDrainsAStream) {
  auto map = open_map();
  map.rivers = {{{-50, 0, 0}, {-4.5F, 0, 0}, 3.0F}};
  map.lakes = {{{0, 0, 0}, 9.0F, 9.0F}};
  auto audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.invalid_river_endpoints, 1) << "a 9 m pond is a fountain, not a lake";

  map.rivers = {{{-50, 0, 0}, {-20, 0, 0}, 3.0F}};
  map.lakes = {{{0, 0, 0}, 40.0F, 40.0F}};
  audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.invalid_river_endpoints, 0) << "a 40 m lake takes a stream";
}

TEST(TerrainTopologyAuditTest, AStreamMayRunThroughAPond) {
  auto map = open_map();
  // The loader cuts a river at a lake's shore, so a stream through a pond
  // arrives as two pieces: one into the pond, one out of it.
  map.rivers = {{{-50, 0, 0}, {-4.5F, 0, 0}, 3.0F}, {{4.5F, 0, 0}, {50, 0, 0}, 3.0F}};
  map.lakes = {{{0, 0, 0}, 9.0F, 9.0F}};
  auto audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.invalid_river_endpoints, 0)
      << "the pond is fed and drained: " << audit.details.join("; ").toStdString();
}

TEST(TerrainTopologyAuditTest, ARoadAcrossARiverNeedsABridgeOrAFord) {
  auto map = open_map();
  map.roads = {{{-50, 0, 0}, {50, 0, 0}, 4.0F}};
  map.rivers = {{{0, 0, -50}, {0, 0, 50}, 6.0F}};
  auto audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.roads_through_water, 1);
  EXPECT_FALSE(audit.passed());

  Game::Map::FordCrossing ford;
  ford.position = {0, 0, 0};
  ford.length = 8.0F;
  map.fords = {ford};
  audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.roads_through_water, 0);

  map.fords.clear();
  map.bridges = {{{-6, 0, 0}, {6, 0, 0}, 5.0F, 0.5F}};
  audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.roads_through_water, 0);
}
