#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <span>
#include <tuple>
#include <vector>

#include "render/ground/building_ground.h"
#include "render/ground/ground_ecology.h"

namespace Render::Ground {

inline constexpr std::size_t k_cover_channels = 4U;

// An inclusive block of cover-mask cells.
struct CoverCells {
  int x0 = 0;
  int z0 = 0;
  int x1 = -1;
  int z1 = -1;

  [[nodiscard]] auto empty() const noexcept -> bool { return x1 < x0 || z1 < z0; }
  [[nodiscard]] auto width() const noexcept -> int { return empty() ? 0 : x1 - x0 + 1; }
  [[nodiscard]] auto height() const noexcept -> int {
    return empty() ? 0 : z1 - z0 + 1;
  }
  [[nodiscard]] auto count() const noexcept -> std::size_t {
    return static_cast<std::size_t>(width()) * static_cast<std::size_t>(height());
  }
  [[nodiscard]] auto intersects(const CoverCells& other) const noexcept -> bool {
    return !empty() && !other.empty() && x0 <= other.x1 && other.x0 <= x1 &&
           z0 <= other.z1 && other.z0 <= z1;
  }
  [[nodiscard]] auto clipped_to(const CoverCells& other) const noexcept -> CoverCells {
    return {std::max(x0, other.x0),
            std::max(z0, other.z0),
            std::min(x1, other.x1),
            std::min(z1, other.z1)};
  }
  void include(const CoverCells& other) noexcept {
    if (other.empty()) {
      return;
    }
    if (empty()) {
      *this = other;
      return;
    }
    x0 = std::min(x0, other.x0);
    z0 = std::min(z0, other.z0);
    x1 = std::max(x1, other.x1);
    z1 = std::max(z1, other.z1);
  }
};

struct CoverRoad {
  float ax = 0.0F;
  float az = 0.0F;
  float bx = 0.0F;
  float bz = 0.0F;
  float width = 3.0F;
};

// A planted spot the town does not pave over.
struct CoverGarden {
  float x = 0.0F;
  float z = 0.0F;
  float reach = 0.0F;
};

// What the building-ground stamp reads besides the footprints.
struct BuildingCoverMap {
  int width = 0;
  int height = 0;
  float tile_size = 1.0F;
  std::span<const CoverRoad> roads;
  std::span<const CoverGarden> gardens;

  [[nodiscard]] auto all_cells() const noexcept -> CoverCells {
    return {0, 0, width - 1, height - 1};
  }
};

namespace building_cover_detail {

inline constexpr float k_verge_scale = 0.36F;
inline constexpr float k_wall_foot = 0.9F;
inline constexpr float k_path_reach = 36.0F;
inline constexpr float k_path_value = 1.25F;
inline constexpr float k_yard_encoding = 2.0F;
inline constexpr float k_deg_to_rad = 0.017453292F;
inline constexpr float k_town_reach = 22.0F;
inline constexpr float k_town_full_lot = 16.0F;
inline constexpr float k_town_floor = 4.0F;
inline constexpr float k_town_span = 1.6F;
inline constexpr float k_path_half_base = 0.55F;
inline constexpr float k_path_half_spread = 0.35F;
inline constexpr float k_path_margin = 1.0F;

[[nodiscard]] inline auto cells_of(const BuildingCoverMap& map,
                                   float min_wx,
                                   float max_wx,
                                   float min_wz,
                                   float max_wz) -> CoverCells {
  const float tile = std::max(map.tile_size, 1e-4F);
  const float half_extent_x = static_cast<float>(map.width) * 0.5F - 0.5F;
  const float half_extent_z = static_cast<float>(map.height) * 0.5F - 0.5F;
  return {std::max(0, static_cast<int>(std::floor(min_wx / tile + half_extent_x))),
          std::max(0, static_cast<int>(std::floor(min_wz / tile + half_extent_z))),
          std::min(map.width - 1,
                   static_cast<int>(std::ceil(max_wx / tile + half_extent_x))),
          std::min(map.height - 1,
                   static_cast<int>(std::ceil(max_wz / tile + half_extent_z)))};
}

[[nodiscard]] inline auto parcel_of(const BuildingGroundFootprint& footprint) -> float {
  return hash_to_01(hash_coords(static_cast<int>(std::lround(footprint.x * 4.0F)),
                                static_cast<int>(std::lround(footprint.z * 4.0F)),
                                0x2C1B3C6DU));
}

[[nodiscard]] inline auto yard_reach(const BuildingGroundFootprint& footprint,
                                     float parcel) -> float {
  return footprint.dwelling ? 1.5F + 1.7F * parcel : 0.55F;
}

[[nodiscard]] inline auto yard_radius(const BuildingGroundFootprint& footprint,
                                      float parcel) -> float {
  const float outer = std::max(yard_reach(footprint, parcel) / k_verge_scale,
                               footprint.dwelling ? k_town_reach : k_wall_foot);
  return std::sqrt(footprint.half_width * footprint.half_width +
                   footprint.half_depth * footprint.half_depth) +
         outer;
}

[[nodiscard]] inline auto widest_road(const BuildingCoverMap& map) -> float {
  float widest = 0.0F;
  for (const auto& road : map.roads) {
    widest = std::max(widest, road.width);
  }
  return widest;
}

} // namespace building_cover_detail

// Every cell one building's ground can write: its yard and town weight, and
// the path it wears to the nearest road. Never smaller than what the stamp
// touches, so a block of cells is rebaked exactly by stamping the footprints
// whose reach meets it.
[[nodiscard]] inline auto building_cover_reach(const BuildingCoverMap& map,
                                               const BuildingGroundFootprint& footprint,
                                               float widest_road) -> CoverCells {
  namespace detail = building_cover_detail;
  float margin = detail::yard_radius(footprint, detail::parcel_of(footprint));
  if (footprint.dwelling && !map.roads.empty()) {
    margin =
        std::max(margin,
                 detail::k_path_reach + widest_road * 0.5F + detail::k_path_half_base +
                     detail::k_path_half_spread + detail::k_path_margin);
  }
  return detail::cells_of(map,
                          footprint.x - margin,
                          footprint.x + margin,
                          footprint.z - margin,
                          footprint.z + margin);
}

// Stamps building ground into the cells of `clip`: a trodden yard and a wet
// wall foot round each footprint, a worn path to the nearest road, and town
// ground where footprints crowd together. `cover` is the whole mask; the cells
// of `clip` must hold the ecology layers alone when this is called.
inline void stamp_building_cover(const BuildingCoverMap& map,
                                 std::span<const BuildingGroundFootprint> footprints,
                                 std::span<float> cover,
                                 const CoverCells& clip_request) {
  namespace detail = building_cover_detail;
  using ecology_detail::step_between;
  const CoverCells clip = clip_request.clipped_to(map.all_cells());
  if (clip.empty() || footprints.empty() || map.width <= 0 || map.height <= 0 ||
      cover.size() < static_cast<std::size_t>(map.width) *
                         static_cast<std::size_t>(map.height) * k_cover_channels) {
    return;
  }
  const float tile = std::max(map.tile_size, 1e-4F);
  const float half_extent_x = static_cast<float>(map.width) * 0.5F - 0.5F;
  const float half_extent_z = static_cast<float>(map.height) * 0.5F - 0.5F;
  const float widest = detail::widest_road(map);

  std::vector<float> town_density(clip.count(), 0.0F);
  auto local_cell = [&](int x, int z) -> std::size_t {
    return static_cast<std::size_t>(z - clip.z0) *
               static_cast<std::size_t>(clip.width()) +
           static_cast<std::size_t>(x - clip.x0);
  };
  auto texel = [&](int x, int z, std::size_t channel) -> float& {
    return cover[(static_cast<std::size_t>(z) * static_cast<std::size_t>(map.width) +
                  static_cast<std::size_t>(x)) *
                     k_cover_channels +
                 channel];
  };
  auto for_cells =
      [&](float min_wx, float max_wx, float min_wz, float max_wz, auto&& visit) {
        const CoverCells cells =
            detail::cells_of(map, min_wx, max_wx, min_wz, max_wz).clipped_to(clip);
        for (int z = cells.z0; z <= cells.z1; ++z) {
          float const wz = (static_cast<float>(z) - half_extent_z) * tile;
          for (int x = cells.x0; x <= cells.x1; ++x) {
            visit(x, z, (static_cast<float>(x) - half_extent_x) * tile, wz);
          }
        }
      };

  for (const auto& footprint : footprints) {
    if (!building_cover_reach(map, footprint, widest).intersects(clip)) {
      continue;
    }
    float const parcel = detail::parcel_of(footprint);
    float const reach = detail::yard_reach(footprint, parcel);
    float const yaw = footprint.yaw_degrees * detail::k_deg_to_rad;
    float const c = std::cos(yaw);
    float const s = std::sin(yaw);
    float const radius = detail::yard_radius(footprint, parcel);

    float const lot_weight =
        footprint.dwelling
            ? footprint.settled *
                  std::clamp((4.0F * footprint.half_width * footprint.half_depth) /
                                 detail::k_town_full_lot,
                             0.08F,
                             1.25F)
            : 0.0F;
    for_cells(
        footprint.x - radius,
        footprint.x + radius,
        footprint.z - radius,
        footprint.z + radius,
        [&](int x, int z, float wx, float wz) {
          float const dx = wx - footprint.x;
          float const dz = wz - footprint.z;
          float const local_x = c * dx - s * dz;
          float const local_z = s * dx + c * dz;
          float const ox = std::max(std::abs(local_x) - footprint.half_width, 0.0F);
          float const oz = std::max(std::abs(local_z) - footprint.half_depth, 0.0F);
          float const distance = std::sqrt(ox * ox + oz * oz);
          float const trodden =
              std::clamp(1.0F - detail::k_verge_scale * distance / reach, 0.0F, 1.0F);
          float& verge = texel(x, z, 1U);
          verge =
              std::max(verge, footprint.settled * trodden * detail::k_yard_encoding);
          float const foot = 1.0F - step_between(0.0F, detail::k_wall_foot, distance);
          if (foot > 0.0F) {
            float& apron = texel(x, z, 3U);
            apron = std::max(apron, footprint.settled * (1.0F + foot));
          }
          town_density[local_cell(x, z)] +=
              lot_weight * std::max(1.0F - distance / detail::k_town_reach, 0.0F);
        });

    if (map.roads.empty() || !footprint.dwelling) {
      continue;
    }
    float best = detail::k_path_reach;
    float target_x = 0.0F;
    float target_z = 0.0F;
    for (const auto& road : map.roads) {
      float const rx = road.bx - road.ax;
      float const rz = road.bz - road.az;
      float const length_sq = rx * rx + rz * rz;
      float t = 0.0F;
      if (length_sq > 1e-6F) {
        t = std::clamp(((footprint.x - road.ax) * rx + (footprint.z - road.az) * rz) /
                           length_sq,
                       0.0F,
                       1.0F);
      }
      float const px = road.ax + rx * t;
      float const pz = road.az + rz * t;
      float const gap =
          std::hypot(px - footprint.x, pz - footprint.z) - road.width * 0.5F;
      if (gap < best) {
        best = gap;
        target_x = px;
        target_z = pz;
      }
    }
    float const clearance = std::max(footprint.half_width, footprint.half_depth);
    if (best >= detail::k_path_reach || best <= clearance) {
      continue;
    }
    float const path_half =
        detail::k_path_half_base + detail::k_path_half_spread * parcel;
    float const sx = footprint.x;
    float const sz = footprint.z;
    float const ex = target_x - sx;
    float const ez = target_z - sz;
    float const path_length_sq = std::max(ex * ex + ez * ez, 1e-6F);
    for_cells(std::min(sx, target_x) - path_half - detail::k_path_margin,
              std::max(sx, target_x) + path_half + detail::k_path_margin,
              std::min(sz, target_z) - path_half - detail::k_path_margin,
              std::max(sz, target_z) + path_half + detail::k_path_margin,
              [&](int x, int z, float wx, float wz) {
                float const t = std::clamp(
                    ((wx - sx) * ex + (wz - sz) * ez) / path_length_sq, 0.0F, 1.0F);
                float const off = std::hypot(sx + ex * t - wx, sz + ez * t - wz);
                float const value =
                    footprint.settled * detail::k_path_value *
                    (1.0F - step_between(path_half * 0.5F, path_half, off));
                float& verge = texel(x, z, 1U);
                verge = std::max(verge, value);
              });
  }

  std::vector<float> garden(clip.count(), 0.0F);
  constexpr float k_garden_core = 2.6F;
  for (const auto& planted : map.gardens) {
    for_cells(planted.x - planted.reach,
              planted.x + planted.reach,
              planted.z - planted.reach,
              planted.z + planted.reach,
              [&](int x, int z, float wx, float wz) {
                float const d = std::hypot(wx - planted.x, wz - planted.z);
                float const g = 1.0F - step_between(k_garden_core, planted.reach, d);
                float& cell = garden[local_cell(x, z)];
                cell = std::max(cell, g);
              });
  }

  for (int z = clip.z0; z <= clip.z1; ++z) {
    for (int x = clip.x0; x <= clip.x1; ++x) {
      std::size_t const cell = local_cell(x, z);
      float const planted = garden[cell];
      float const town =
          std::clamp((town_density[cell] - detail::k_town_floor) / detail::k_town_span,
                     0.0F,
                     1.0F) *
          (1.0F - planted);
      float& verge = texel(x, z, 1U);
      if (planted > 0.0F) {

        verge *= 1.0F - (0.85F * planted);
      }
      if (town > 0.0F) {
        verge = std::max(verge, detail::k_yard_encoding + town);
      }
    }
  }
}

// The blocks of cells whose building ground differs between two sets of
// footprints: the reach of every footprint that is in one set and not the
// other, with blocks that touch joined. Buildings far apart stay separate
// blocks, so two changes at opposite ends of a city do not rebake what lies
// between them. Empty when the sets hold the same footprints.
[[nodiscard]] inline auto changed_building_cover(
    const BuildingCoverMap& map,
    std::span<const BuildingGroundFootprint> before,
    std::span<const BuildingGroundFootprint> after) -> std::vector<CoverCells> {
  auto key = [](const BuildingGroundFootprint& f) {
    return std::tie(
        f.x, f.z, f.half_width, f.half_depth, f.yaw_degrees, f.settled, f.dwelling);
  };
  auto less = [&key](const BuildingGroundFootprint& a,
                     const BuildingGroundFootprint& b) {
    return key(a) < key(b);
  };
  std::vector<BuildingGroundFootprint> old_set(before.begin(), before.end());
  std::vector<BuildingGroundFootprint> new_set(after.begin(), after.end());
  std::sort(old_set.begin(), old_set.end(), less);
  std::sort(new_set.begin(), new_set.end(), less);
  std::vector<BuildingGroundFootprint> differing;
  std::set_symmetric_difference(old_set.begin(),
                                old_set.end(),
                                new_set.begin(),
                                new_set.end(),
                                std::back_inserter(differing),
                                less);
  // A town appearing at once is a full bake; joining its blocks one by one
  // would only find that out slowly.
  constexpr std::size_t k_most_separate_changes = 256U;
  if (differing.size() > k_most_separate_changes) {
    return {map.all_cells()};
  }
  const float widest = building_cover_detail::widest_road(map);
  std::vector<CoverCells> blocks;
  for (const auto& footprint : differing) {
    CoverCells block = building_cover_reach(map, footprint, widest);
    if (block.empty()) {
      continue;
    }
    for (auto it = blocks.begin(); it != blocks.end();) {
      if (it->intersects(block)) {
        block.include(*it);
        blocks.erase(it);
        it = blocks.begin();
      } else {
        ++it;
      }
    }
    blocks.push_back(block);
  }
  return blocks;
}

} // namespace Render::Ground
