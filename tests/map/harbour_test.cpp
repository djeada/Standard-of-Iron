#include <QDir>
#include <QString>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <optional>
#include <ranges>
#include <string>
#include <vector>

#include "game/map/bridge_geometry.h"
#include "game/map/harbour.h"
#include "game/map/map_definition.h"
#include "game/map/map_loader.h"
#include "game/map/terrain_topology_audit.h"
#include "game/util/turned_box.h"
#include "game/visuals/vessels.h"

namespace {

using Game::Map::Harbour;
using Game::Map::HullFault;
using Game::Map::MapDefinition;
using Game::Map::Mooring;
using Game::Map::VesselKind;
using Game::Systems::PlanarPoint;

// The docks of the game stand so far inland of the line their water is cut to.
constexpr float k_inland = 2.25F;
constexpr float k_channel = 40.0F;

// A straight canal along x with its middle at z 0.
auto a_canal() -> MapDefinition {
  MapDefinition map;
  map.grid = {.width = 201, .height = 201, .tile_size = 1.0F};
  Game::Map::RiverSegment canal;
  canal.start = {-100.0F, -0.6F, 0.0F};
  canal.end = {100.0F, -0.6F, 0.0F};
  canal.width = k_channel;
  canal.elevation_mode = Game::Map::WaterElevationMode::Authored;
  map.rivers = {canal};
  return map;
}

// A dock on the near bank that looks out over it.
void add_dock(MapDefinition& map, float x, float further_inland = 0.0F) {
  Game::Map::StructureEntry dock;
  dock.type = Game::Units::SpawnType::Marketplace;
  dock.style = QStringLiteral("dock");
  dock.geometry = Game::Map::PointStructureGeometry{
      {x,
       0.0F,
       -Game::Map::cut_channel_quay_half_width(k_channel) - k_inland - further_inland}};
  map.structures.push_back(dock);
}

auto corners_and_sides(const Game::Systems::TurnedBox& hull)
    -> std::vector<PlanarPoint> {
  std::vector<PlanarPoint> points;
  for (int i = -8; i <= 8; ++i) {
    float const share = static_cast<float>(i) / 8.0F;
    for (float const side : {-1.0F, 1.0F}) {
      points.push_back(hull.world({.x = hull.half_x * side, .z = hull.half_z * share}));
      points.push_back(hull.world({.x = hull.half_x * share, .z = hull.half_z * side}));
    }
  }
  return points;
}

// Everything a hull must be clear of, asked of the drawn water and the decks
// themselves and not of the rule that placed it.
void expect_every_hull_afloat(const MapDefinition& map,
                              const Harbour& harbour,
                              const std::string& name) {
  float const padding = Game::Map::drawn_lake_padding(map.grid.tile_size);
  for (auto const& mooring : harbour.moorings) {
    std::string const where = name + ": vessel at " + std::to_string(mooring.at.x) +
                              ", " + std::to_string(mooring.at.z);
    for (auto const& at : corners_and_sides(mooring.hull())) {
      EXPECT_TRUE(
          Game::Map::drawn_water_level_at(map.rivers, map.lakes, padding, at.x, at.z))
          << where << " lies on the bank";
      for (auto const& bridge : map.bridges) {
        auto const seen = Game::Map::bridge_coordinates(bridge, at.x, at.z);
        EXPECT_FALSE(seen.along > 0.0F && seen.along < seen.length &&
                     seen.across < bridge.width * 0.5F)
            << where << " goes through a bridge";
      }
    }
    for (auto const& other : harbour.moorings) {
      EXPECT_FALSE(&other != &mooring &&
                   Game::Systems::overlap(mooring.hull(), other.hull()))
          << where << " goes through its neighbour";
    }
  }
}

auto kinds_of(const Harbour& harbour) -> std::vector<VesselKind> {
  std::vector<VesselKind> kinds;
  kinds.reserve(harbour.moorings.size());
  for (auto const& mooring : harbour.moorings) {
    kinds.push_back(mooring.kind);
  }
  return kinds;
}

} // namespace

TEST(Harbour, EveryVesselOfEveryMapIsAfloatAndClearOfBridgesAndNeighbours) {
  const QDir maps(QStringLiteral("assets/maps"));
  int vessels = 0;
  for (auto const& file : maps.entryList({QStringLiteral("map_*.json")}, QDir::Files)) {
    MapDefinition map;
    QString error;
    ASSERT_TRUE(
        Game::Map::MapLoader::load_from_json_file(maps.filePath(file), map, &error))
        << file.toStdString() << ": " << error.toStdString();
    auto const harbour = Game::Map::plan_harbour(map);
    expect_every_hull_afloat(map, harbour, file.toStdString());
    EXPECT_EQ(Game::Map::audit_terrain_topology(map).docks_without_berth, 0)
        << file.toStdString() << ": move the docks that map_cli audit lists";
    vessels += static_cast<int>(harbour.moorings.size());
  }
  EXPECT_GT(vessels, 40) << "Rome and Carthage are harbour towns";
}

TEST(Harbour, ARowOfDocksIsBusyAndNobodyLiesInAnybodysWay) {
  auto map = a_canal();
  for (int lot = -6; lot <= 6; ++lot) {
    add_dock(map, 5.5F * static_cast<float>(lot));
  }
  auto const harbour = Game::Map::plan_harbour(map);
  expect_every_hull_afloat(map, harbour, "a row of docks");
  EXPECT_TRUE(harbour.idle.empty());
  auto const kinds = kinds_of(harbour);
  EXPECT_GT(std::ranges::count(kinds, VesselKind::Boat), 0);
  EXPECT_GT(std::ranges::count(kinds, VesselKind::Merchantman) +
                std::ranges::count(kinds, VesselKind::Galley),
            3)
      << "a quay with no ships at it is not a harbour";
}

TEST(Harbour, NoHullEverLiesUnderABridge) {
  for (float bridge = -9.0F; bridge <= 9.0F; bridge += 0.5F) {
    auto map = a_canal();
    for (int lot = -1; lot <= 1; ++lot) {
      add_dock(map, 5.5F * static_cast<float>(lot));
    }
    map.bridges.push_back(
        {.start = {bridge, 0.4F, -26.0F}, .end = {bridge, 0.4F, 26.0F}, .width = 4.0F});
    expect_every_hull_afloat(
        map, Game::Map::plan_harbour(map), "a bridge at " + std::to_string(bridge));
  }
}

TEST(Harbour, ADockWithoutWaterIsReportedAndStaysEmpty) {
  auto map = a_canal();
  add_dock(map, 0.0F, 3.0F);
  auto const harbour = Game::Map::plan_harbour(map);
  EXPECT_TRUE(harbour.moorings.empty());
  ASSERT_EQ(harbour.idle.size(), 1U);
  EXPECT_EQ(harbour.idle.front().fault, HullFault::Aground);

  auto const audit = Game::Map::audit_terrain_topology(map);
  EXPECT_EQ(audit.docks_without_berth, 1);
  EXPECT_FALSE(audit.passed());
  EXPECT_TRUE(std::ranges::any_of(audit.findings, [](auto const& finding) {
    return finding.problem == Game::Map::TopologyProblem::DockWithoutBerth;
  })) << "the map editor points at what the audit finds";
}

TEST(Harbour, AHullMayTouchNothingButWater) {
  auto map = a_canal();
  map.bridges.push_back(
      {.start = {20.0F, 0.4F, -26.0F}, .end = {20.0F, 0.4F, 26.0F}, .width = 4.0F});
  auto const waters = Game::Map::waters_of(map);
  auto const boat = [](float x, float z, float yaw) {
    return Game::Visuals::Vessels::hull_box(VesselKind::Boat, {.x = x, .z = z}, yaw);
  };
  EXPECT_EQ(Game::Map::hull_in_open_water(waters, boat(0.0F, 0.0F, 30.0F), 0.4F),
            std::nullopt);
  EXPECT_EQ(Game::Map::hull_in_open_water(waters, boat(20.0F, 0.0F, 90.0F), 0.4F),
            HullFault::Bridge);
  EXPECT_EQ(Game::Map::hull_in_open_water(waters, boat(0.0F, 22.0F, 0.0F), 0.4F),
            HullFault::Aground);
}
