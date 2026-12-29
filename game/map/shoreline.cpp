#include "shoreline.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <ranges>

#include "map_definition.h"
#include "terrain.h"
#include "terrain_features.h"

namespace Game::Map {

namespace {

constexpr float k_far = std::numeric_limits<float>::max();

struct OnAxis {
  float share;
  float off;
};

auto on_axis(const RiverSegment& river, float x, float z) -> OnAxis {
  float const delta_x = river.end.x() - river.start.x();
  float const delta_z = river.end.z() - river.start.z();
  float const length_sq = (delta_x * delta_x) + (delta_z * delta_z);
  float const t = length_sq < 1.0e-8F ? 0.0F
                                      : std::clamp((((x - river.start.x()) * delta_x) +
                                                    ((z - river.start.z()) * delta_z)) /
                                                       length_sq,
                                                   0.0F,
                                                   1.0F);
  return {.share = t,
          .off = std::hypot(x - (river.start.x() + (delta_x * t)),
                            z - (river.start.z() + (delta_z * t)))};
}

// The ribbon wanders and swells, but never this far from its axis.
auto farthest_bank(const RiverSegment& river) -> float {
  return river_drawn_half_width(river.width) + river.width;
}

auto river_reach(const RiverSegment& river, float x, float z) -> float {
  auto const [t, off_axis] = on_axis(river, x, z);
  // Far from the river its exact line does not matter.
  if (off_axis > farthest_bank(river)) {
    return river_drawn_half_width(river.width) - off_axis;
  }
  RibbonCrossSection const section = river_drawn_cross_section(river, t);
  return section.half_width -
         std::hypot(x - section.center.x(), z - section.center.z());
}

auto lake_reach(const Lake& lake, float padding, float x, float z) -> float {
  constexpr float k_degrees = 0.01745329251994329577F;
  float const angle = -lake.rotation_deg * k_degrees;
  float const dx = x - lake.center.x();
  float const dz = z - lake.center.z();
  float const local_x = (dx * std::cos(angle)) - (dz * std::sin(angle));
  float const local_z = (dx * std::sin(angle)) + (dz * std::cos(angle));
  float const unit_x = local_x / std::max((lake.width * 0.5F) + padding, 0.0001F);
  float const unit_z = local_z / std::max((lake.depth * 0.5F) + padding, 0.0001F);
  float const radial = std::hypot(unit_x, unit_z);
  if (radial < 1.0e-3F) {
    return std::min(lake.width, lake.depth) * 0.5F;
  }
  float const shore = lake_boundary_scale(lake, std::atan2(unit_z, unit_x));
  return std::hypot(local_x, local_z) * ((shore / radial) - 1.0F);
}

auto off_ford(const TerrainHeightMap& map, float x, float z) -> float {
  if (!map.has_fords()) {
    return k_far;
  }
  float const tile = std::max(map.get_tile_size(), 0.0001F);
  float const grid_x = (x / tile) + (static_cast<float>(map.get_width()) * 0.5F) - 0.5F;
  float const grid_z =
      (z / tile) + (static_cast<float>(map.get_height()) * 0.5F) - 0.5F;
  int const cell_x = static_cast<int>(std::lround(grid_x));
  int const cell_z = static_cast<int>(std::lround(grid_z));
  float nearest = k_far;
  for (int dz = -1; dz <= 1; ++dz) {
    for (int dx = -1; dx <= 1; ++dx) {
      if (!map.is_ford_cell(cell_x + dx, cell_z + dz)) {
        continue;
      }
      float const gap_x =
          std::max(0.0F, std::abs(grid_x - static_cast<float>(cell_x + dx)) - 0.5F);
      float const gap_z =
          std::max(0.0F, std::abs(grid_z - static_cast<float>(cell_z + dz)) - 0.5F);
      nearest = std::min(nearest, std::hypot(gap_x, gap_z) * tile);
    }
  }
  return nearest;
}

} // namespace

auto waters_of(const TerrainHeightMap& map) -> Waters {
  return {.rivers = map.get_river_segments(),
          .lakes = map.get_lakes(),
          .bridges = map.get_bridges(),
          .tile_size = map.get_tile_size()};
}

auto waters_of(const MapDefinition& map) -> Waters {
  return {.rivers = map.rivers,
          .lakes = map.lakes,
          .bridges = map.bridges,
          .tile_size = map.grid.tile_size};
}

auto rivers_near(const Waters& waters,
                 float world_x,
                 float world_z,
                 float radius) -> std::vector<RiverSegment> {
  std::vector<RiverSegment> near;
  std::ranges::copy_if(waters.rivers, std::back_inserter(near), [&](auto const& river) {
    return on_axis(river, world_x, world_z).off <= farthest_bank(river) + radius;
  });
  return near;
}

auto water_reach(const Waters& waters, float world_x, float world_z) -> float {
  float reach = -k_far;
  for (auto const& river : waters.rivers) {
    reach = std::max(reach, river_reach(river, world_x, world_z));
  }
  float const padding = drawn_lake_padding(waters.tile_size);
  for (auto const& lake : waters.lakes) {
    reach = std::max(reach, lake_reach(lake, padding, world_x, world_z));
  }
  return reach;
}

// He may walk along the top of a rail, and the water begins past its outer face.
auto off_bridge(const Waters& waters, float world_x, float world_z) -> float {
  float nearest = k_far;
  for (auto const& bridge : waters.bridges) {
    auto const at = bridge_coordinates(bridge, world_x, world_z);
    if (at.length <= 0.0F) {
      continue;
    }
    auto const profile = bridge_profile_at(bridge, waters.tile_size, at.along);
    float const run =
        bridge_visual_landing_run(std::max(bridge.width, k_min_bridge_width));
    float const beyond_end =
        std::max({0.0F, -run - at.along, at.along - at.length - run});
    float const beyond_rail =
        std::max(0.0F, at.across - profile.rail_centre - profile.rail_half_thickness);
    nearest = std::min(nearest, std::hypot(beyond_end, beyond_rail));
  }
  return nearest;
}

auto open_water_depth(const TerrainHeightMap& map,
                      float world_x,
                      float world_z,
                      float shallows) -> float {
  auto const waters = waters_of(map);
  float const depth = water_reach(waters, world_x, world_z) - shallows;
  if (depth <= 0.0F) {
    return 0.0F;
  }
  return std::min(
      {depth, off_bridge(waters, world_x, world_z), off_ford(map, world_x, world_z)});
}

} // namespace Game::Map
