#pragma once

#include <QStringList>
#include <QVector3D>

#include <cstdint>
#include <vector>

#include "map_definition.h"

namespace Game::Map {

// What a map's roads and water must do to read as real country: every road
// end reaches the map edge, joins another road, a bridge or a paved square,
// or stops at a building, a landmark or a wood it leads to; every river end reaches the
// map edge, joins another river or meets the shore of a body of water big enough to
// feed it; no road runs into a river without a bridge or a ford; and at every dock a
// boat finds water enough, clear of the banks, the bridges, the houses and the vessels
// that lie at the next one.
//
// map_cli audit, the map editor's network check, the Arena terrain review and
// the map tests all ask this one function, so a map passes or fails the same
// way everywhere.

// A road end stops at a building when it comes within this far of its walls.
inline constexpr float k_road_doorstep_reach = 4.0F;
// A road leads to a landmark when it stops within this many tiles of its
// centre, and to a wood when it stops within this many tiles of its edge.
inline constexpr float k_road_landmark_reach = 12.0F;
inline constexpr float k_road_forest_reach = 1.0F;
// A lake feeds or drains a river only when its narrower side is at least this
// long, and at least k_lake_river_width_ratio times the river's width.
inline constexpr float k_min_river_lake_extent = 16.0F;
inline constexpr float k_lake_river_width_ratio = 3.0F;

enum class TopologyProblem : std::uint8_t {
  DetachedRoads,
  DeadRoadEnd,
  RiverEndsInland,
  RoadThroughWater,
  HillWithOneApproach,
  UnanchoredLake,
  DockWithoutBerth,
};

struct TopologyFinding {
  TopologyProblem problem = TopologyProblem::DeadRoadEnd;
  QVector3D position;
  QString detail;
};

struct TerrainTopologyAudit {
  int road_components = 0;
  int river_components = 0;
  int invalid_river_endpoints = 0;
  int dead_road_ends = 0;
  int roads_through_water = 0;
  int hills_without_two_approaches = 0;
  int tactically_unanchored_lakes = 0;
  int docks_without_berth = 0;
  QStringList issues;

  QStringList details;
  // Every detail again, with the place it is about, for tools that point at it.
  std::vector<TopologyFinding> findings;

  [[nodiscard]] auto passed() const -> bool { return issues.isEmpty(); }
};

[[nodiscard]] auto
audit_terrain_topology(const MapDefinition& map) -> TerrainTopologyAudit;

} // namespace Game::Map
