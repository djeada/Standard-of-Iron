#include "terrain_topology_audit.h"

#include <QVector2D>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <optional>
#include <vector>

#include "../units/building_body.h"
#include "harbour.h"

namespace Game::Map {
namespace {

class DisjointSet {
public:
  explicit DisjointSet(std::size_t count)
      : m_parent(count) {
    std::iota(m_parent.begin(), m_parent.end(), std::size_t{0});
  }

  auto find(std::size_t value) -> std::size_t {
    while (m_parent[value] != value) {
      m_parent[value] = m_parent[m_parent[value]];
      value = m_parent[value];
    }
    return value;
  }

  void join(std::size_t a, std::size_t b) {
    a = find(a);
    b = find(b);
    if (a != b) {
      m_parent[b] = a;
    }
  }

private:
  std::vector<std::size_t> m_parent;
};

auto xz_distance_sq(const QVector3D& a, const QVector3D& b) -> float {
  const float dx = a.x() - b.x();
  const float dz = a.z() - b.z();
  return dx * dx + dz * dz;
}

auto segment_distance_sq(const QVector3D& point,
                         const QVector3D& start,
                         const QVector3D& end) -> float {
  QVector2D const p(point.x(), point.z());
  QVector2D const a(start.x(), start.z());
  QVector2D const b(end.x(), end.z());
  QVector2D const ab = b - a;
  const float length_sq = ab.lengthSquared();
  const float t =
      length_sq > 0.0001F
          ? std::clamp(QVector2D::dotProduct(p - a, ab) / length_sq, 0.0F, 1.0F)
          : 0.0F;
  return (p - (a + ab * t)).lengthSquared();
}

auto segments_intersect(const QVector3D& a0,
                        const QVector3D& a1,
                        const QVector3D& b0,
                        const QVector3D& b1) -> bool {
  auto cross =
      [](const QVector3D& origin, const QVector3D& first, const QVector3D& second) {
        return (first.x() - origin.x()) * (second.z() - origin.z()) -
               (first.z() - origin.z()) * (second.x() - origin.x());
      };
  const float ab0 = cross(a0, a1, b0);
  const float ab1 = cross(a0, a1, b1);
  const float ba0 = cross(b0, b1, a0);
  const float ba1 = cross(b0, b1, a1);
  constexpr float epsilon = 0.0001F;
  const bool collinear = std::abs(ab0) <= epsilon && std::abs(ab1) <= epsilon &&
                         std::abs(ba0) <= epsilon && std::abs(ba1) <= epsilon;
  if (collinear) {
    const auto overlaps = [](float a_start, float a_end, float b_start, float b_end) {
      constexpr float overlap_epsilon = 0.0001F;
      return std::max(std::min(a_start, a_end), std::min(b_start, b_end)) <=
             std::min(std::max(a_start, a_end), std::max(b_start, b_end)) +
                 overlap_epsilon;
    };
    return overlaps(a0.x(), a1.x(), b0.x(), b1.x()) &&
           overlaps(a0.z(), a1.z(), b0.z(), b1.z());
  }
  return ((ab0 <= epsilon && ab1 >= -epsilon) || (ab1 <= epsilon && ab0 >= -epsilon)) &&
         ((ba0 <= epsilon && ba1 >= -epsilon) || (ba1 <= epsilon && ba0 >= -epsilon));
}

template <typename Segment>
auto segment_component_count(
    const std::vector<Segment>& segments,
    float join_distance,
    std::size_t counted_segment_count = std::numeric_limits<std::size_t>::max(),
    std::vector<std::size_t>* out_component = nullptr) -> int {
  if (segments.empty()) {
    return 0;
  }
  DisjointSet sets(segments.size());
  const float join_sq = join_distance * join_distance;
  // A city has thousands of road segments and nearly every pair lies streets
  // apart. Two segments whose boxes are further apart than they could join
  // across need none of the five tests below.
  struct Box {
    float min_x, max_x, min_z, max_z;
  };
  const float box_margin = join_distance + 1.0F;
  std::vector<Box> boxes;
  boxes.reserve(segments.size());
  for (const auto& segment : segments) {
    boxes.push_back({std::min(segment.start.x(), segment.end.x()) - box_margin,
                     std::max(segment.start.x(), segment.end.x()) + box_margin,
                     std::min(segment.start.z(), segment.end.z()) - box_margin,
                     std::max(segment.start.z(), segment.end.z()) + box_margin});
  }
  for (std::size_t first = 0; first < segments.size(); ++first) {
    const Box& a = boxes[first];
    for (std::size_t second = first + 1; second < segments.size(); ++second) {
      const Box& b = boxes[second];
      if (a.max_x < b.min_x || b.max_x < a.min_x || a.max_z < b.min_z ||
          b.max_z < a.min_z) {
        continue;
      }
      if (segments_intersect(segments[first].start,
                             segments[first].end,
                             segments[second].start,
                             segments[second].end) ||
          segment_distance_sq(segments[first].start,
                              segments[second].start,
                              segments[second].end) <= join_sq ||
          segment_distance_sq(segments[first].end,
                              segments[second].start,
                              segments[second].end) <= join_sq ||
          segment_distance_sq(segments[second].start,
                              segments[first].start,
                              segments[first].end) <= join_sq ||
          segment_distance_sq(segments[second].end,
                              segments[first].start,
                              segments[first].end) <= join_sq) {
        sets.join(first, second);
      }
    }
  }
  std::vector<std::size_t> roots;
  const std::size_t count = std::min(counted_segment_count, segments.size());
  roots.reserve(count);
  for (std::size_t index = 0; index < count; ++index) {
    roots.push_back(sets.find(index));
  }
  if (out_component != nullptr) {
    *out_component = roots;
  }
  std::sort(roots.begin(), roots.end());
  return static_cast<int>(std::unique(roots.begin(), roots.end()) - roots.begin());
}

auto river_channels_touch(const RiverSegment& first,
                          const RiverSegment& second,
                          float tolerance) -> bool {
  const float reach = first.width * 0.5F + second.width * 0.5F + tolerance;
  const float reach_sq = reach * reach;
  return segments_intersect(first.start, first.end, second.start, second.end) ||
         segment_distance_sq(first.start, second.start, second.end) <= reach_sq ||
         segment_distance_sq(first.end, second.start, second.end) <= reach_sq ||
         segment_distance_sq(second.start, first.start, first.end) <= reach_sq ||
         segment_distance_sq(second.end, first.start, first.end) <= reach_sq;
}

auto river_component_count(const std::vector<RiverSegment>& rivers,
                           float tolerance) -> int {
  if (rivers.empty()) {
    return 0;
  }
  DisjointSet sets(rivers.size());
  for (std::size_t first = 0; first < rivers.size(); ++first) {
    for (std::size_t second = first + 1; second < rivers.size(); ++second) {
      if (river_channels_touch(rivers[first], rivers[second], tolerance)) {
        sets.join(first, second);
      }
    }
  }
  std::vector<std::size_t> roots;
  roots.reserve(rivers.size());
  for (std::size_t index = 0; index < rivers.size(); ++index) {
    roots.push_back(sets.find(index));
  }
  std::sort(roots.begin(), roots.end());
  return static_cast<int>(std::unique(roots.begin(), roots.end()) - roots.begin());
}

auto touches_map_boundary(const QVector3D& point,
                          const MapDefinition& map,
                          float tolerance) -> bool {
  const float half_width = (map.grid.width - 1) * map.grid.tile_size * 0.5F;
  const float half_height = (map.grid.height - 1) * map.grid.tile_size * 0.5F;
  return std::abs(point.x()) >= half_width - tolerance ||
         std::abs(point.z()) >= half_height - tolerance;
}

// One authored road or river: the loader splits a polyline into segments
// laid end to end, so a chain is a run of segments each starting where the
// previous one ended.
struct Chain {
  std::size_t first = 0;
  std::size_t last = 0;
  bool closed = false;
};

template <typename Segment>
auto chains_of(const std::vector<Segment>& segments) -> std::vector<Chain> {
  constexpr float k_same_point_sq = 0.0001F;
  std::vector<Chain> chains;
  for (std::size_t index = 0; index < segments.size(); ++index) {
    if (index == 0 || chains.empty() ||
        xz_distance_sq(segments[index].start, segments[index - 1].end) >
            k_same_point_sq) {
      chains.push_back({index, index, false});
    } else {
      chains.back().last = index;
    }
  }
  for (auto& chain : chains) {
    chain.closed = chain.last > chain.first &&
                   xz_distance_sq(segments[chain.first].start,
                                  segments[chain.last].end) <= k_same_point_sq;
  }
  return chains;
}

auto proper_crossing(const QVector3D& a0,
                     const QVector3D& a1,
                     const QVector3D& b0,
                     const QVector3D& b1) -> std::optional<QVector3D> {
  auto cross = [](const QVector3D& o, const QVector3D& p, const QVector3D& q) {
    return (p.x() - o.x()) * (q.z() - o.z()) - (p.z() - o.z()) * (q.x() - o.x());
  };
  const float d1 = cross(a0, a1, b0);
  const float d2 = cross(a0, a1, b1);
  const float d3 = cross(b0, b1, a0);
  const float d4 = cross(b0, b1, a1);
  if (((d1 > 0.0F) == (d2 > 0.0F)) || ((d3 > 0.0F) == (d4 > 0.0F))) {
    return std::nullopt;
  }
  const float t = d3 / (d3 - d4);
  return a0 + (a1 - a0) * t;
}

struct BuildingReach {
  QVector3D centre;
  float radius = 0.0F;
};

// Every building on the map as a circle round its drawn footprint. Walls are
// not destinations: a road that stops at a wall, away from a gate, stops at
// nothing.
auto building_reaches(const MapDefinition& map) -> std::vector<BuildingReach> {
  constexpr float k_unlisted_building_side = 8.0F;
  std::vector<BuildingReach> reaches;
  reaches.reserve(map.structures.size());
  for (const auto& structure : map.structures) {
    if (structure.type == Game::Units::SpawnType::WallSegment ||
        structure.type == Game::Units::SpawnType::WallLadder) {
      continue;
    }
    const auto* point = std::get_if<PointStructureGeometry>(&structure.geometry);
    if (point == nullptr) {
      continue;
    }
    const auto extent = Game::Units::find_building_body_world_extent(
        Game::Units::spawn_type_name(structure.type));
    const float width = extent ? extent->width : k_unlisted_building_side;
    const float depth = extent ? extent->depth : k_unlisted_building_side;
    reaches.push_back({point->position, std::hypot(width, depth) * 0.5F});
  }
  return reaches;
}

// Whether the road end at the start (or end) of `chain` meets something: the
// map edge, another road's paving - a crossing street or a square laid as
// strips of road - a bridge deck, its own road further along (a loop), or a
// building, landmark or wood it leads to.
auto road_end_is_met(const MapDefinition& map,
                     const std::vector<Chain>& chains,
                     std::size_t chain_index,
                     bool at_start,
                     const std::vector<BuildingReach>& buildings,
                     float join_distance) -> bool {
  const Chain& chain = chains[chain_index];
  const auto& roads = map.roads;
  const RoadSegment& own = roads[at_start ? chain.first : chain.last];
  const QVector3D end = at_start ? own.start : own.end;
  const float own_half = std::max(own.width * 0.5F, join_distance);
  const float tile_size = std::max(map.grid.tile_size, 0.1F);

  if (touches_map_boundary(end, map, std::max(tile_size * 2.0F, own.width))) {
    return true;
  }
  for (std::size_t other = 0; other < chains.size(); ++other) {
    if (other == chain_index) {
      continue;
    }
    for (std::size_t index = chains[other].first; index <= chains[other].last;
         ++index) {
      const float reach = roads[index].width * 0.5F + own_half;
      if (segment_distance_sq(end, roads[index].start, roads[index].end) <=
          reach * reach) {
        return true;
      }
    }
  }
  for (const auto& bridge : map.bridges) {
    const float reach = bridge.width * 0.5F + own_half;
    if (segment_distance_sq(end, bridge.start, bridge.end) <= reach * reach) {
      return true;
    }
  }

  const float loop_reach = own.width * 0.5F + join_distance;
  float walked = 0.0F;
  const std::size_t count = chain.last - chain.first + 1;
  for (std::size_t step = 0; step < count; ++step) {
    const std::size_t index = at_start ? chain.first + step : chain.last - step;
    if (walked > loop_reach * 3.0F + 2.0F &&
        segment_distance_sq(end, roads[index].start, roads[index].end) <=
            loop_reach * loop_reach) {
      return true;
    }
    walked += std::sqrt(xz_distance_sq(roads[index].start, roads[index].end));
  }

  const auto leads_to = [&end](float x, float z, float reach) {
    return xz_distance_sq(end, QVector3D(x, 0.0F, z)) <= reach * reach;
  };
  if (std::any_of(map.landmarks.begin(), map.landmarks.end(), [&](const auto& place) {
        return leads_to(place.x, place.z, k_road_landmark_reach * tile_size);
      })) {
    return true;
  }
  if (std::any_of(map.terrain.begin(), map.terrain.end(), [&](const auto& feature) {
        return feature.type == TerrainType::Forest &&
               leads_to(feature.center_x,
                        feature.center_z,
                        feature.radius + k_road_forest_reach * tile_size);
      })) {
    return true;
  }

  return std::any_of(buildings.begin(), buildings.end(), [&](const auto& building) {
    return leads_to(building.centre.x(),
                    building.centre.z(),
                    building.radius + k_road_doorstep_reach);
  });
}

// Whether `lake` is open water a river can rise from or run into: the sea at
// the map's edge, or a lake big enough for the river, not a fountain pond.
auto lake_takes_river(const Lake& lake,
                      const MapDefinition& map,
                      float river_width,
                      float tile_size) -> bool {
  if (touches_map_boundary(
          lake.center, map, std::max(lake.width, lake.depth) * 0.5F + tile_size)) {
    return true;
  }
  return std::min(lake.width, lake.depth) >=
         std::max(k_min_river_lake_extent, river_width * k_lake_river_width_ratio);
}

auto format_point(const QVector3D& point) -> QString {
  return QStringLiteral("(%1, %2)")
      .arg(static_cast<double>(point.x()), 0, 'f', 1)
      .arg(static_cast<double>(point.z()), 0, 'f', 1);
}

auto what_is_in_the_way(HullFault fault) -> QString {
  switch (fault) {
  case HullFault::Aground:
    return QStringLiteral("it would lie on the bank");
  case HullFault::Bridge:
    return QStringLiteral("a bridge is in the way");
  case HullFault::Building:
    return QStringLiteral("a building is in the way");
  case HullFault::Vessel:
    return QStringLiteral("the vessel of the next dock is in the way");
  }
  return {};
}

auto entrance_cluster_count(const TerrainFeature& hill, float tile_size) -> int {
  if (hill.entrances.empty()) {
    return 0;
  }
  const float extent = std::max(1.0F, std::min(hill.width, hill.depth));
  const float cluster_distance = std::max(tile_size * 2.5F, extent * 0.12F);
  const float cluster_sq = cluster_distance * cluster_distance;
  DisjointSet sets(hill.entrances.size());
  for (std::size_t first = 0; first < hill.entrances.size(); ++first) {
    for (std::size_t second = first + 1; second < hill.entrances.size(); ++second) {
      if (xz_distance_sq(hill.entrances[first], hill.entrances[second]) <= cluster_sq) {
        sets.join(first, second);
      }
    }
  }
  std::vector<std::size_t> roots;
  roots.reserve(hill.entrances.size());
  for (std::size_t index = 0; index < hill.entrances.size(); ++index) {
    roots.push_back(sets.find(index));
  }
  std::sort(roots.begin(), roots.end());
  return static_cast<int>(std::unique(roots.begin(), roots.end()) - roots.begin());
}

} // namespace

auto audit_terrain_topology(const MapDefinition& map) -> TerrainTopologyAudit {
  TerrainTopologyAudit audit;
  const float tile_size = std::max(map.grid.tile_size, 0.1F);
  const float join_distance = tile_size * 1.75F;

  std::vector<RoadSegment> navigable_roads = map.roads;
  navigable_roads.reserve(map.roads.size() + map.bridges.size());
  for (const auto& bridge : map.bridges) {
    navigable_roads.push_back(
        {bridge.start, bridge.end, bridge.width, QStringLiteral("paved")});
  }
  std::vector<std::size_t> road_component;
  audit.road_components = segment_component_count(
      navigable_roads, join_distance, map.roads.size(), &road_component);
  if (audit.road_components > 1) {
    audit.issues.push_back(QStringLiteral("road network has %1 disconnected components")
                               .arg(audit.road_components));

    std::vector<std::size_t> ordered = road_component;
    std::sort(ordered.begin(), ordered.end());
    std::size_t main_root = ordered.front();
    std::size_t main_size = 0;
    for (std::size_t begin = 0; begin < ordered.size();) {
      std::size_t end = begin;
      while (end < ordered.size() && ordered[end] == ordered[begin]) {
        ++end;
      }
      if (end - begin > main_size) {
        main_size = end - begin;
        main_root = ordered[begin];
      }
      begin = end;
    }
    std::vector<std::size_t> reported;
    for (std::size_t index = 0; index < road_component.size(); ++index) {
      const std::size_t root = road_component[index];
      if (root == main_root ||
          std::find(reported.begin(), reported.end(), root) != reported.end()) {
        continue;
      }
      reported.push_back(root);
      const auto size = static_cast<int>(
          std::count(road_component.begin(), road_component.end(), root));
      const auto& road = map.roads[index];
      audit.details.push_back(
          QStringLiteral("road %1 starts a detached network of %2 segment(s) at "
                         "(%3, %4) -> (%5, %6)")
              .arg(index)
              .arg(size)
              .arg(static_cast<double>(road.start.x()), 0, 'f', 1)
              .arg(static_cast<double>(road.start.z()), 0, 'f', 1)
              .arg(static_cast<double>(road.end.x()), 0, 'f', 1)
              .arg(static_cast<double>(road.end.z()), 0, 'f', 1));
      audit.findings.push_back(
          {TopologyProblem::DetachedRoads, road.start, audit.details.back()});
    }
  }

  const auto road_chains = chains_of(map.roads);
  const auto buildings = building_reaches(map);
  for (std::size_t chain = 0; chain < road_chains.size(); ++chain) {
    if (road_chains[chain].closed) {
      continue;
    }
    for (const bool at_start : {true, false}) {
      if (road_end_is_met(
              map, road_chains, chain, at_start, buildings, join_distance)) {
        continue;
      }
      const auto& segment =
          map.roads[at_start ? road_chains[chain].first : road_chains[chain].last];
      const QVector3D end = at_start ? segment.start : segment.end;
      ++audit.dead_road_ends;
      audit.details.push_back(
          QStringLiteral("road ends in nothing at %1: carry it on to a road, a "
                         "building, a landmark, a wood or the map edge, or cut it "
                         "back")
              .arg(format_point(end)));
      audit.findings.push_back(
          {TopologyProblem::DeadRoadEnd, end, audit.details.back()});
    }
  }
  if (audit.dead_road_ends > 0) {
    audit.issues.push_back(
        QStringLiteral("%1 road ends lead nowhere").arg(audit.dead_road_ends));
  }

  audit.river_components = river_component_count(map.rivers, join_distance);
  const auto river_chains = chains_of(map.rivers);
  const auto end_of = [&](std::size_t chain, bool at_start) -> const RiverSegment& {
    return map.rivers[at_start ? river_chains[chain].first : river_chains[chain].last];
  };
  const auto end_tolerance = [&](const RiverSegment& segment) {
    return std::max(std::max(tile_size * 2.0F, segment.width), 0.25F);
  };
  // The loader cuts a river where it runs through a lake. A lake a river
  // flows into and out of again is a pond on the stream, fed and drained,
  // however small: its shore anchors both cut ends.
  std::vector<int> river_ends_on_lake(map.lakes.size(), 0);
  for (std::size_t chain = 0; chain < river_chains.size(); ++chain) {
    if (river_chains[chain].closed) {
      continue;
    }
    for (const bool at_start : {true, false}) {
      const auto& segment = end_of(chain, at_start);
      const QVector3D endpoint = at_start ? segment.start : segment.end;
      for (std::size_t lake = 0; lake < map.lakes.size(); ++lake) {
        if (point_on_lake_boundary(
                map.lakes[lake], endpoint.x(), endpoint.z(), end_tolerance(segment))) {
          ++river_ends_on_lake[lake];
        }
      }
    }
  }
  for (std::size_t chain = 0; chain < river_chains.size(); ++chain) {
    if (river_chains[chain].closed) {
      continue;
    }
    for (const bool at_start : {true, false}) {
      const auto& segment =
          map.rivers[at_start ? river_chains[chain].first : river_chains[chain].last];
      const QVector3D endpoint = at_start ? segment.start : segment.end;
      // A river's own reach does not join it: on a broad river drawn in short
      // pieces the last piece but one lies within a bank's width of the end.
      bool joined = false;
      for (std::size_t other = 0; other < river_chains.size() && !joined; ++other) {
        if (other == chain) {
          continue;
        }
        for (std::size_t index = river_chains[other].first;
             index <= river_chains[other].last;
             ++index) {
          const float bank_reach = map.rivers[index].width * 0.5F + join_distance;
          if (segment_distance_sq(endpoint,
                                  map.rivers[index].start,
                                  map.rivers[index].end) <= bank_reach * bank_reach) {
            joined = true;
            break;
          }
        }
      }
      const float water_tolerance = std::max(tile_size * 2.0F, segment.width);
      bool at_open_water = false;
      for (std::size_t lake = 0; lake < map.lakes.size() && !at_open_water; ++lake) {
        at_open_water =
            (river_ends_on_lake[lake] >= 2 ||
             lake_takes_river(map.lakes[lake], map, segment.width, tile_size)) &&
            point_on_lake_boundary(
                map.lakes[lake], endpoint.x(), endpoint.z(), end_tolerance(segment));
      }
      if (joined || at_open_water ||
          touches_map_boundary(endpoint, map, water_tolerance)) {
        continue;
      }
      ++audit.invalid_river_endpoints;
      audit.details.push_back(
          QStringLiteral("river ends inside the map at %1: run it to the map "
                         "edge, into another river or to the shore of open water")
              .arg(format_point(endpoint)));
      audit.findings.push_back(
          {TopologyProblem::RiverEndsInland, endpoint, audit.details.back()});
    }
  }
  if (audit.invalid_river_endpoints > 0) {
    audit.issues.push_back(QStringLiteral("%1 river endpoints terminate inside the map")
                               .arg(audit.invalid_river_endpoints));
  }

  for (const auto& river : map.rivers) {
    for (const auto& road : map.roads) {
      const auto crossing =
          proper_crossing(road.start, road.end, river.start, river.end);
      if (!crossing) {
        continue;
      }
      const bool bridged =
          std::any_of(map.bridges.begin(), map.bridges.end(), [&](const auto& bridge) {
            const float reach = bridge.width * 0.5F + 2.0F;
            return segment_distance_sq(*crossing, bridge.start, bridge.end) <=
                   reach * reach;
          });
      const bool forded =
          std::any_of(map.fords.begin(), map.fords.end(), [&](const auto& ford) {
            const float reach = ford.length * 0.5F + river.width;
            return xz_distance_sq(*crossing, ford.position) <= reach * reach;
          });
      if (bridged || forded) {
        continue;
      }
      ++audit.roads_through_water;
      audit.details.push_back(
          QStringLiteral("road runs into the river at %1 with no bridge or ford")
              .arg(format_point(*crossing)));
      audit.findings.push_back(
          {TopologyProblem::RoadThroughWater, *crossing, audit.details.back()});
    }
  }
  if (audit.roads_through_water > 0) {
    audit.issues.push_back(
        QStringLiteral("%1 roads cross a river with no bridge or ford")
            .arg(audit.roads_through_water));
  }

  for (std::size_t index = 0; index < map.terrain.size(); ++index) {
    const auto& feature = map.terrain[index];
    if (feature.type != TerrainType::Hill) {
      continue;
    }
    const int approaches = entrance_cluster_count(feature, tile_size);
    if (approaches < 2) {
      ++audit.hills_without_two_approaches;
      audit.details.push_back(
          QStringLiteral("terrain %1: hill at (%2, %3), %4 x %5, has %6 approach(es)")
              .arg(index)
              .arg(static_cast<double>(feature.center_x), 0, 'f', 1)
              .arg(static_cast<double>(feature.center_z), 0, 'f', 1)
              .arg(static_cast<double>(feature.width), 0, 'f', 0)
              .arg(static_cast<double>(feature.depth), 0, 'f', 0)
              .arg(approaches));
      audit.findings.push_back({TopologyProblem::HillWithOneApproach,
                                QVector3D(feature.center_x, 0.0F, feature.center_z),
                                audit.details.back()});
    }
  }
  if (audit.hills_without_two_approaches > 0) {
    audit.issues.push_back(QStringLiteral("%1 tactical hills have fewer than two "
                                          "distinct defended approaches")
                               .arg(audit.hills_without_two_approaches));
  }

  for (const auto& lake : map.lakes) {
    const float lake_extent = std::max(lake.width, lake.depth) * 0.5F;
    bool anchored = touches_map_boundary(lake.center, map, lake_extent + tile_size);
    if (!anchored) {
      const float influence = lake_extent + tile_size * 3.0F;
      for (const auto& road : map.roads) {
        if (segment_distance_sq(lake.center, road.start, road.end) <=
            influence * influence) {
          anchored = true;
          break;
        }
      }
    }
    if (!anchored) {
      ++audit.tactically_unanchored_lakes;
      audit.details.push_back(
          QStringLiteral("lake at (%1, %2) constrains no route and touches no edge")
              .arg(static_cast<double>(lake.center.x()), 0, 'f', 1)
              .arg(static_cast<double>(lake.center.z()), 0, 'f', 1));
      audit.findings.push_back(
          {TopologyProblem::UnanchoredLake, lake.center, audit.details.back()});
    }
  }
  if (audit.tactically_unanchored_lakes > 0) {
    audit.issues.push_back(QStringLiteral("%1 lakes neither constrain a route nor "
                                          "anchor a map boundary")
                               .arg(audit.tactically_unanchored_lakes));
  }

  for (auto const& idle : plan_harbour(map).idle) {
    auto const& dock =
        std::get<PointStructureGeometry>(map.structures[idle.dock].geometry).position;
    ++audit.docks_without_berth;
    audit.details.push_back(
        QStringLiteral("dock at %1 has no room for a boat: %2")
            .arg(format_point(dock), what_is_in_the_way(idle.fault)));
    audit.findings.push_back(
        {TopologyProblem::DockWithoutBerth, dock, audit.details.back()});
  }
  if (audit.docks_without_berth > 0) {
    audit.issues.push_back(QStringLiteral("%1 docks have no room for a boat")
                               .arg(audit.docks_without_berth));
  }

  return audit;
}

} // namespace Game::Map
