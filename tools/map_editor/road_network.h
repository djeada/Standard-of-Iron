#pragma once

#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>

#include "map_data.h"

namespace MapEditor {

inline constexpr double k_road_join_tolerance = 2.5;
inline constexpr double k_road_snap_reach = 10.0;

struct RoadNearMiss {
  int element = -1;
  bool at_start = true;
  QPointF end;
  QPointF target;
  int target_element = -1;
  double gap = 0.0;
};

struct RoadNetworkReport {
  int road_count = 0;
  int connector_count = 0;
  QVector<QVector<int>> groups;
  QVector<RoadNearMiss> near_misses;

  [[nodiscard]] auto connected() const -> bool { return groups.size() <= 1; }
  [[nodiscard]] auto summary() const -> QString;
};

[[nodiscard]] auto is_road_network_element(const LinearElement& element) -> bool;

[[nodiscard]] auto
analyse_road_network(const QVector<LinearElement>& elements,
                     double tolerance = k_road_join_tolerance,
                     double snap_reach = k_road_snap_reach) -> RoadNetworkReport;

[[nodiscard]] auto snapped(const LinearElement& element,
                           const RoadNearMiss& miss) -> LinearElement;

// The game's own terrain topology audit (game/map/terrain_topology_audit.h)
// run on the document as it stands in the editor, unsaved edits included:
// road ends that lead nowhere, rivers that stop inside the map, roads that
// run into a river without a bridge or ford. The same rule map_cli audit and
// the map tests apply.
struct TerrainCheckFinding {
  // Where the problem is, in the document's own coordinates.
  QPointF at;
  QString text;
  // Stable id of the rule, shared with map_cli audit: roads.dead_end,
  // roads.detached, rivers.inland, roads.through_water, hills.one_approach,
  // lakes.unanchored.
  QString check_id;
};

struct TerrainCheckReport {
  bool loaded = false;
  QString load_error;
  int dead_road_ends = 0;
  int river_ends_inland = 0;
  int roads_through_water = 0;
  QStringList issues;
  QVector<TerrainCheckFinding> findings;

  [[nodiscard]] auto passed() const -> bool { return loaded && issues.isEmpty(); }
};

[[nodiscard]] auto check_terrain_topology(const MapData& data) -> TerrainCheckReport;

} // namespace MapEditor
