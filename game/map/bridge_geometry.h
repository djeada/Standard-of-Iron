#pragma once

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <vector>

#include "river_ribbon.h"
#include "terrain_features.h"

namespace Game::Map {

inline constexpr float k_min_bridge_width = 8.0F;

struct Bridge {
  QVector3D start;
  QVector3D end;
  float width = k_min_bridge_width;
  float height = 0.5F;
};

[[nodiscard]] inline auto xz_cross(const QVector3D& a,
                                   const QVector3D& b) noexcept -> float {
  return a.x() * b.z() - a.z() * b.x();
}

inline constexpr float k_max_oblique_bridge_span = 3.0F;

[[nodiscard]] inline auto bridge_required_half_length_for_river(
    const Bridge& bridge, const RiverSegment& river) noexcept -> std::optional<float> {
  QVector3D const bridge_vec = bridge.end - bridge.start;
  QVector3D const river_vec = river.end - river.start;
  float const bridge_len = std::hypot(bridge_vec.x(), bridge_vec.z());
  float const river_len = std::hypot(river_vec.x(), river_vec.z());
  if (bridge_len < 1.0e-4F || river_len < 1.0e-4F) {
    return std::nullopt;
  }

  float const cross = xz_cross(bridge_vec, river_vec);
  float const sin_angle = std::abs(cross) / (bridge_len * river_len);
  if (sin_angle < 1.0e-4F) {
    return std::nullopt;
  }

  QVector3D const diff = river.start - bridge.start;
  float const t = xz_cross(diff, river_vec) / cross;
  float const s = xz_cross(diff, bridge_vec) / cross;
  if (t < 0.0F || t > 1.0F || s < 0.0F || s > 1.0F) {
    return std::nullopt;
  }

  float const perpendicular_half = river.width * 0.5F;
  float const oblique_half = perpendicular_half / sin_angle;
  return std::min(oblique_half, perpendicular_half * k_max_oblique_bridge_span);
}

[[nodiscard]] inline constexpr auto bridge_abutment_reach(float bridge_width) -> float {
  return std::clamp(bridge_width * 0.14F, 0.7F, 1.3F);
}

inline constexpr float k_river_drawn_edge_scale = 1.30F;

inline constexpr float k_river_drawn_meander_reach = 0.16F;

inline constexpr float k_water_bank_clearance = 0.6F;

[[nodiscard]] inline constexpr auto river_drawn_half_width(float river_width) -> float {
  return river_width *
         ((0.5F * k_river_drawn_edge_scale) + k_river_drawn_meander_reach);
}

// A river given its own water level, deep below its banks, is a cut channel:
// a harbour arm, a canal, a moat. Its bed runs flat out to this line and the
// land stands above it as a quay, where a river that follows the terrain
// shelves away over many metres. Docks are planned against this line, 2.25 m
// inland of it.
inline constexpr float k_cut_channel_quay_scale = 1.15F;

[[nodiscard]] inline constexpr auto
cut_channel_quay_half_width(float river_width) -> float {
  return river_width * 0.5F * k_cut_channel_quay_scale;
}

// What is drawn of a river's water. A cut channel is as straight as its quays and full
// to the foot of the walls behind that line; any other river wanders and swells.
[[nodiscard]] inline constexpr auto
river_ribbon_shape(float river_width, bool cut_channel) -> RibbonShape {
  if (!cut_channel) {
    return k_river_ribbon_shape;
  }
  constexpr float k_to_the_wall = 1.0F;
  return {.width_scale = k_cut_channel_quay_scale,
          .margin = std::min(k_to_the_wall,
                             river_drawn_half_width(river_width) -
                                 cut_channel_quay_half_width(river_width))};
}

[[nodiscard]] inline constexpr auto
river_bank_standing_half_width(float river_width) -> float {
  return river_drawn_half_width(river_width) + k_water_bank_clearance;
}

[[nodiscard]] inline constexpr auto
bridge_walkable_half_width(float bridge_width) -> float {
  return std::max((bridge_width * 0.5F) - k_water_bank_clearance, bridge_width * 0.25F);
}

[[nodiscard]] inline constexpr auto
bridge_parapet_half_thickness(float bridge_width) -> float {
  return std::clamp(bridge_width * 0.045F, 0.16F, 0.34F);
}

[[nodiscard]] inline constexpr auto
bridge_parapet_centre_offset(float deck_half_width, float bridge_width) -> float {
  return std::max(deck_half_width -
                      (bridge_parapet_half_thickness(bridge_width) * 0.45F),
                  deck_half_width * 0.72F);
}

inline constexpr float k_bridge_min_bank_landing = 1.0F;

inline constexpr float k_bridge_max_bank_landing = 1.5F;

[[nodiscard]] inline constexpr auto bridge_bank_landing(float bridge_width,
                                                        float river_width) -> float {
  return std::clamp(std::max(bridge_width * 0.06F, river_width * 0.03F),
                    k_bridge_min_bank_landing,
                    k_bridge_max_bank_landing);
}

[[nodiscard]] inline constexpr auto
bridge_visual_landing_run(float bridge_width) -> float {
  return bridge_abutment_reach(bridge_width);
}

[[nodiscard]] inline auto bridge_ease(float t) -> float {
  float const x = std::clamp(t, 0.0F, 1.0F);
  return x * x * (3.0F - 2.0F * x);
}

// A bridge's cross-section as it is drawn, `along` metres from its start. Past
// either end the deck flares out and its rails sink into the bank, so a rail
// stands where this says and nowhere else. The mesh is built from it, and the
// commander walks against it.
struct BridgeProfile {
  float blend{0.0F};
  float landing{0.0F};
  float deck_half_width{0.0F};
  float rail_centre{0.0F};
  float rail_half_thickness{0.0F};
  float rail_height{0.0F};
};

[[nodiscard]] inline auto
bridge_profile_at(const Bridge& bridge, float tile_size, float along) -> BridgeProfile {
  float const width = std::max(bridge.width, k_min_bridge_width);
  float const run = bridge_visual_landing_run(width);
  float const drawn_length =
      std::hypot(bridge.end.x() - bridge.start.x(), bridge.end.z() - bridge.start.z()) +
      (run * 2.0F);
  float const from_start = along + run;
  float const from_end = drawn_length - from_start;
  float const fade =
      std::max(std::min(std::clamp(width * 0.70F, tile_size * 1.60F, tile_size * 4.00F),
                        drawn_length * 0.45F),
               0.001F);

  BridgeProfile profile;
  profile.blend = bridge_ease(from_start / fade) * bridge_ease(from_end / fade);
  profile.landing = bridge_ease(std::min(from_start, from_end) / run);
  profile.deck_half_width = width * 0.5F * (1.0F + (0.22F * (1.0F - profile.blend)));
  profile.rail_centre = bridge_parapet_centre_offset(profile.deck_half_width, width);
  profile.rail_half_thickness = bridge_parapet_half_thickness(width);
  profile.rail_height = std::clamp(width * 0.13F, 0.55F, 0.92F) *
                        (0.46F + (0.54F * profile.blend)) * profile.landing;
  return profile;
}

// Where a point lies on a bridge: along it from its start, and off its axis.
struct BridgeCoordinates {
  float along{0.0F};
  float across{0.0F};
  float length{0.0F};
};

[[nodiscard]] inline auto bridge_coordinates(const Bridge& bridge,
                                             float world_x,
                                             float world_z) -> BridgeCoordinates {
  float const axis_x = bridge.end.x() - bridge.start.x();
  float const axis_z = bridge.end.z() - bridge.start.z();
  float const length = std::hypot(axis_x, axis_z);
  if (length < 0.01F) {
    return {};
  }
  float const offset_x = world_x - bridge.start.x();
  float const offset_z = world_z - bridge.start.z();
  return {.along = ((offset_x * axis_x) + (offset_z * axis_z)) / length,
          .across = std::abs((offset_z * axis_x) - (offset_x * axis_z)) / length,
          .length = length};
}

// How far a body of `radius` reaches into the nearer rail: 0 when clear of it.
[[nodiscard]] inline auto bridge_rail_penetration(const BridgeProfile& profile,
                                                  float across,
                                                  float radius) -> float {
  if (profile.rail_height <= 0.0F) {
    return 0.0F;
  }
  float const reach = profile.rail_half_thickness + radius;
  return std::max(0.0F, reach - std::abs(across - profile.rail_centre));
}

[[nodiscard]] inline auto river_drawn_cross_section(const RiverSegment& river,
                                                    float t) -> RibbonCrossSection {
  return sample_ribbon_cross_section(
      river.start,
      river.end,
      river.width,
      t,
      river_ribbon_shape(river.width,
                         river.elevation_mode == WaterElevationMode::Authored));
}

[[nodiscard]] inline constexpr auto drawn_lake_padding(float tile_size) -> float {
  return std::max(tile_size, 0.15F);
}

[[nodiscard]] inline auto drawn_water_level_at(const std::vector<RiverSegment>& rivers,
                                               const std::vector<Lake>& lakes,
                                               float lake_padding,
                                               float world_x,
                                               float world_z) -> std::optional<float> {
  std::optional<float> level;
  const auto raise = [&level](float candidate) {
    level = level.has_value() ? std::max(*level, candidate) : candidate;
  };

  for (const RiverSegment& river : rivers) {
    float const delta_x = river.end.x() - river.start.x();
    float const delta_z = river.end.z() - river.start.z();
    float const length_sq = (delta_x * delta_x) + (delta_z * delta_z);
    float const t = length_sq < 1.0e-8F
                        ? 0.0F
                        : std::clamp((((world_x - river.start.x()) * delta_x) +
                                      ((world_z - river.start.z()) * delta_z)) /
                                         length_sq,
                                     0.0F,
                                     1.0F);
    if (std::hypot(world_x - (river.start.x() + delta_x * t),
                   world_z - (river.start.z() + delta_z * t)) >
        river_drawn_half_width(river.width)) {
      continue;
    }
    RibbonCrossSection const section = river_drawn_cross_section(river, t);
    if (std::hypot(world_x - section.center.x(), world_z - section.center.z()) >
        section.half_width) {
      continue;
    }
    raise(river.start.y() + (river.end.y() - river.start.y()) * t);
  }

  for (const Lake& lake : lakes) {
    if (point_in_lake(lake, world_x, world_z, lake_padding)) {
      raise(lake.center.y());
    }
  }
  return level;
}

inline constexpr float k_bridge_deck_flare = 1.25F;

[[nodiscard]] inline auto
drawn_water_level_under_bridge(const Bridge& bridge,
                               const std::vector<RiverSegment>& rivers,
                               const std::vector<Lake>& lakes,
                               float lake_padding,
                               float along_from,
                               float along_to) -> std::optional<float> {
  QVector3D direction = bridge.end - bridge.start;
  direction.setY(0.0F);
  float const length = direction.length();
  if (length < 1.0e-4F || along_to < along_from) {
    return std::nullopt;
  }
  direction /= length;
  QVector3D const perpendicular(-direction.z(), 0.0F, direction.x());
  float const half_width =
      std::max(bridge.width, k_min_bridge_width) * 0.5F * k_bridge_deck_flare;

  constexpr float k_sample_spacing = 0.5F;
  int const along_samples = std::max(
      1, static_cast<int>(std::ceil((along_to - along_from) / k_sample_spacing)));
  int const lateral_samples =
      std::max(2, static_cast<int>(std::ceil(half_width * 2.0F / k_sample_spacing)));

  std::optional<float> level;
  for (int along_index = 0; along_index <= along_samples; ++along_index) {
    float const along = along_from + (along_to - along_from) *
                                         static_cast<float>(along_index) /
                                         static_cast<float>(along_samples);
    for (int lateral_index = 0; lateral_index <= lateral_samples; ++lateral_index) {
      float const lateral =
          half_width *
          ((static_cast<float>(lateral_index) / static_cast<float>(lateral_samples)) *
               2.0F -
           1.0F);
      QVector3D const point =
          bridge.start + direction * along + perpendicular * lateral;
      if (auto const water =
              drawn_water_level_at(rivers, lakes, lake_padding, point.x(), point.z());
          water.has_value() && (!level.has_value() || *water > *level)) {
        level = water;
      }
    }
  }
  return level;
}

struct RiverWaterReach {
  float behind = 0.0F;
  float ahead = 0.0F;
};

[[nodiscard]] inline auto
drawn_water_reach_across(const RiverSegment& river,
                         float crossing_t,
                         const QVector3D& crossing,
                         const QVector3D& span_dir,
                         float deck_half_width) -> RiverWaterReach {
  QVector3D const river_vec = river.end - river.start;
  float const river_len = std::hypot(river_vec.x(), river_vec.z());
  float const channel_half = river.width * 0.5F;
  RiverWaterReach reach{channel_half, channel_half};
  if (river_len < 1.0e-4F) {
    return reach;
  }

  constexpr float k_sample_spacing = 0.5F;
  int const samples = std::max(
      2, static_cast<int>(std::ceil(deck_half_width * 2.0F / k_sample_spacing)));
  float const t_half = deck_half_width / river_len;
  for (int index = 0; index <= samples; ++index) {
    float const lateral =
        (static_cast<float>(index) / static_cast<float>(samples)) * 2.0F - 1.0F;
    float const t = std::clamp(crossing_t + t_half * lateral, 0.0F, 1.0F);
    RibbonCrossSection const section = river_drawn_cross_section(river, t);
    float const offset = QVector3D::dotProduct(section.center - crossing, span_dir);
    reach.behind = std::max(reach.behind, section.half_width - offset);
    reach.ahead = std::max(reach.ahead, section.half_width + offset);
  }
  return reach;
}

[[nodiscard]] inline auto closest_point_on_segment(const QVector3D& point,
                                                   const QVector3D& start,
                                                   const QVector3D& end) -> QVector3D {
  QVector3D const segment = end - start;
  float const length_sq = (segment.x() * segment.x()) + (segment.z() * segment.z());
  if (length_sq < 1.0e-6F) {
    return start;
  }
  float const t = std::clamp((((point.x() - start.x()) * segment.x()) +
                              ((point.z() - start.z()) * segment.z())) /
                                 length_sq,
                             0.0F,
                             1.0F);
  return start + segment * t;
}

inline constexpr float k_bridge_widest_skew_degrees = 12.0F;

// How a deck stands on the bank under its end: the dry ground between the end and
// the water, and how far the shore runs off square to it.
struct BridgeLanding {
  float dry_ground{0.0F};
  float shore_slope{0.0F};
};

[[nodiscard]] inline auto bridge_landing_at_end(const Bridge& bridge,
                                                const std::vector<RiverSegment>& rivers)
    -> std::optional<BridgeLanding> {
  float const width = std::max(bridge.width, k_min_bridge_width);
  float const length =
      std::hypot(bridge.end.x() - bridge.start.x(), bridge.end.z() - bridge.start.z());
  if (length < 1.0e-4F) {
    return std::nullopt;
  }
  QVector3D const inward((bridge.start.x() - bridge.end.x()) / length,
                         0.0F,
                         (bridge.start.z() - bridge.end.z()) / length);
  QVector3D const across(-inward.z(), 0.0F, inward.x());
  auto const covered = [&](float along, float aside) {
    QVector3D const point = bridge.end + (inward * along) + (across * aside);
    return drawn_water_level_at(rivers, {}, 0.0F, point.x(), point.z()).has_value();
  };

  constexpr int k_lines_each_side = 4;
  constexpr float k_step = 0.25F;
  float const line_spacing = width * 0.5F * k_bridge_deck_flare / k_lines_each_side;
  BridgeLanding landing{.dry_ground = length};
  float spread = 0.0F;
  for (int line = -k_lines_each_side; line <= k_lines_each_side; ++line) {
    float const aside = line_spacing * static_cast<float>(line);
    float dry = -bridge_visual_landing_run(width);
    while (dry <= length && !covered(dry, aside)) {
      dry += k_step;
    }
    if (dry > length) {
      return std::nullopt;
    }
    landing.dry_ground = std::min(landing.dry_ground, dry);
    landing.shore_slope += aside * dry;
    spread += aside * aside;
  }
  landing.shore_slope /= spread;
  return landing;
}

// Whether a bridge already runs from bank to bank, square to its shores.
// scripts/fix-map-bridges.py holds every shipped map to the same rule.
[[nodiscard]] inline auto
bridge_stands_on_both_banks(const Bridge& bridge,
                            const std::vector<RiverSegment>& rivers) -> bool {
  float const deepest = std::max(bridge.width, k_min_bridge_width) * 0.5F;
  float const steepest =
      std::tan(k_bridge_widest_skew_degrees * std::numbers::pi_v<float> / 180.0F);
  auto const stands = [&](const Bridge& seen_from_start) {
    auto const landing = bridge_landing_at_end(seen_from_start, rivers);
    return landing.has_value() && landing->dry_ground >= k_water_bank_clearance &&
           landing->dry_ground <= deepest && std::abs(landing->shore_slope) <= steepest;
  };
  return stands(bridge) &&
         stands({bridge.end, bridge.start, bridge.width, bridge.height});
}

// A bridge that is only sketched, as in the map editor, is squared to the river it
// crosses and stretched to its banks. One that stands right keeps its place.
inline void fit_bridge_span_to_riverbanks(Bridge& bridge,
                                          const std::vector<RiverSegment>& rivers) {
  QVector3D const bridge_vec = bridge.end - bridge.start;
  float const bridge_len = std::hypot(bridge_vec.x(), bridge_vec.z());
  if (bridge_len < 1.0e-4F || bridge_stands_on_both_banks(bridge, rivers)) {
    return;
  }
  QVector3D const dir(bridge_vec.x() / bridge_len, 0.0F, bridge_vec.z() / bridge_len);

  auto apply = [&](const RiverSegment& river,
                   float river_t,
                   const QVector3D& crossing) {
    QVector3D const river_vec = river.end - river.start;
    float const river_len = std::hypot(river_vec.x(), river_vec.z());
    QVector3D span_dir = dir;
    if (river_len >= 1.0e-4F) {
      span_dir = QVector3D(-river_vec.z() / river_len, 0.0F, river_vec.x() / river_len);
      if (QVector3D::dotProduct(span_dir, dir) < 0.0F) {
        span_dir = -span_dir;
      }
    }

    float const deck_half_width = std::max(bridge.width, k_min_bridge_width) * 0.5F;
    RiverWaterReach const water =
        drawn_water_reach_across(river, river_t, crossing, span_dir, deck_half_width);
    float const past_water =
        k_water_bank_clearance + bridge_bank_landing(bridge.width, river.width);
    float behind = water.behind + past_water;
    float ahead = water.ahead + past_water;

    float const shortfall = (deck_half_width * 2.0F) + 0.01F - (behind + ahead);
    if (shortfall > 0.0F) {
      behind += shortfall * 0.5F;
      ahead += shortfall * 0.5F;
    }

    bridge.start = crossing - span_dir * behind;
    bridge.end = crossing + span_dir * ahead;
  };

  for (const RiverSegment& river : rivers) {
    if (!bridge_required_half_length_for_river(bridge, river).has_value()) {
      continue;
    }

    QVector3D const river_vec = river.end - river.start;
    float const cross = xz_cross(bridge_vec, river_vec);
    QVector3D const diff = river.start - bridge.start;
    float const t = xz_cross(diff, river_vec) / cross;
    float const s = xz_cross(diff, bridge_vec) / cross;

    apply(river, s, bridge.start + dir * (t * bridge_len));
    return;
  }

  QVector3D const midpoint = (bridge.start + bridge.end) * 0.5F;
  const RiverSegment* nearest = nullptr;
  QVector3D nearest_point;
  float nearest_distance = 0.0F;

  for (const RiverSegment& river : rivers) {
    QVector3D const on_river =
        closest_point_on_segment(midpoint, river.start, river.end);
    float const distance =
        std::hypot(on_river.x() - midpoint.x(), on_river.z() - midpoint.z());
    if (distance > river.width * k_max_oblique_bridge_span) {
      continue;
    }
    if (nearest == nullptr || distance < nearest_distance) {
      nearest = &river;
      nearest_point = on_river;
      nearest_distance = distance;
    }
  }

  if (nearest == nullptr) {
    return;
  }

  QVector3D const river_vec = nearest->end - nearest->start;
  float const river_len_sq =
      (river_vec.x() * river_vec.x()) + (river_vec.z() * river_vec.z());
  float const river_t =
      river_len_sq < 1.0e-8F
          ? 0.0F
          : (((nearest_point.x() - nearest->start.x()) * river_vec.x()) +
             ((nearest_point.z() - nearest->start.z()) * river_vec.z())) /
                river_len_sq;
  apply(*nearest, river_t, nearest_point);
}

[[nodiscard]] inline auto bridge_arch_curve(float t) -> float {

  float const clamped_t = std::clamp(t, 0.0F, 1.0F);
  float const s = std::sin(std::numbers::pi_v<float> * clamped_t);
  return s * s;
}

inline constexpr float k_min_bridge_deck_rise = 0.72F;

inline constexpr float k_bridge_rise_per_width = 0.075F;

inline constexpr float k_river_bank_max_grade = 0.35F;

inline constexpr float k_river_bank_max_blend_cells = 26.0F;

inline constexpr float k_bridge_deck_visual_lift = 0.12F;

inline constexpr float k_bridge_water_clearance = 0.10F;

[[nodiscard]] inline constexpr auto
bridge_abutment_floor_over_water(float water_level) -> float {
  return water_level + k_bridge_water_clearance - k_bridge_deck_visual_lift;
}

inline constexpr float k_bridge_landing_thickness = 0.06F;

inline constexpr float k_bridge_max_entry_grade = 0.11F;

[[nodiscard]] inline auto bridge_max_rise_for_span(float span) -> float {
  float const safe_span = std::max(span, 0.5F);
  float const angular = std::numbers::pi_v<float> / safe_span;
  float const entry_slope =
      safe_span > 4.0F ? angular * std::sin(2.0F * angular) : angular;
  return k_bridge_max_entry_grade / entry_slope;
}

[[nodiscard]] inline auto bridge_effective_height(const Bridge& bridge) -> float {
  float const span =
      std::hypot(bridge.end.x() - bridge.start.x(), bridge.end.z() - bridge.start.z());
  return std::min(std::max({bridge.height,
                            k_min_bridge_deck_rise,
                            bridge.width * k_bridge_rise_per_width}),
                  bridge_max_rise_for_span(span));
}

[[nodiscard]] inline auto bridge_deck_world_y(const Bridge& bridge, float t) -> float {
  float const clamped_t = std::clamp(t, 0.0F, 1.0F);
  float const base_y =
      bridge.start.y() * (1.0F - clamped_t) + bridge.end.y() * clamped_t;
  return base_y + k_bridge_deck_visual_lift +
         bridge_effective_height(bridge) * bridge_arch_curve(clamped_t);
}

inline constexpr float k_bridge_entry_margin_tiles = 1.0F;
inline constexpr float k_bridge_cell_half_span_tiles = 0.5F;

} // namespace Game::Map
