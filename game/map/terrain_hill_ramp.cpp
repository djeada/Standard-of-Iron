#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "terrain_build_internal.h"
#include "terrain_hill_stamp.h"

namespace Game::Map::terrain_build {

namespace {

constexpr int k_ramp_extra_steps = 7;
constexpr float k_ramp_steepness_exponent = 0.92F;
constexpr float k_ramp_side_run_cells = 4.00F;
constexpr float k_embankment_run_per_metre = 1.2F;
constexpr float k_ramp_bowl_exponent = 1.30F;
constexpr float k_ramp_top_width_scale = 0.95F;

constexpr float k_outward_steps_fraction = 0.90F;
constexpr int k_outward_steps_min = 8;
constexpr int k_outward_steps_max = 24;

constexpr float k_mouth_soften_strength = 0.045F;
constexpr float k_floor_flatten_strength = 0.075F;
constexpr float k_shoulder_raise_strength = 0.065F;

[[nodiscard]] auto smoothstep(float a, float b, float x) -> float {
  const float t = std::clamp((x - a) / std::max(1e-4F, b - a), 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

[[nodiscard]] auto smootherstep(float t) -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * t * (t * (t * 6.0F - 15.0F) + 10.0F);
}

[[nodiscard]] auto mouth_openness(float climb) -> float {
  return 1.0F - smoothstep(0.18F, 0.58F, climb);
}

} // namespace

void HillStamp::open_cell(int idx) {
  if (m_layers.types[idx] == TerrainType::Flat) {
    m_layers.types[idx] = TerrainType::Hill;
  }
  m_footing[idx] = HillFooting::Ramp;
  m_ctx.erosion_protected[idx] = 1;
}

auto HillStamp::locate_ramp_axis(HillShapePoint entrance) const
    -> std::optional<RampAxis> {
  const auto axis_towards = [&](HillShapePoint target) -> RampAxis {
    const float dx = target.x - entrance.x;
    const float dz = target.z - entrance.z;
    const float length = std::hypot(dx, dz);
    const float scale = 1.0F / std::max(length, 0.001F);
    return {entrance, dx * scale, dz * scale, length};
  };
  const RampAxis to_center = axis_towards(m_frame.center);
  const HillShapeGeometry& shape = m_landform.shape;
  const HillShapePoint local = m_frame.to_local(entrance.x, entrance.z);
  const RampAxis axis = shape.is_shaped()
                            ? axis_towards(m_frame.to_grid(
                                  hill_shape_ramp_target(local.x, local.z, shape)))
                            : to_center;
  const RampAxis& chosen = axis.length < 0.001F ? to_center : axis;
  return chosen.length < 0.001F ? std::nullopt : std::optional(chosen);
}

auto HillStamp::steps_to_crown(const RampAxis& axis, int limit) const -> int {
  for (int step = 0; step < limit; ++step) {
    const float x = std::round(axis.entrance.x + axis.dir_x * float(step));
    const float z = std::round(axis.entrance.z + axis.dir_z * float(step));
    if (!m_layers.in_bounds(int(x), int(z))) {
      return limit;
    }
    if (distances_at({x, z}).crown <= 1.0F) {
      return std::max(1, step);
    }
  }
  return limit;
}

auto HillStamp::measure_ramp(const RampAxis& axis,
                             float entrance_radius) const -> RampLayout {
  const int limit = int(axis.length) + 3;
  const int inward = std::min(limit, steps_to_crown(axis, limit) + k_ramp_extra_steps);
  const int outward =
      std::clamp(int(std::round(float(inward) * k_outward_steps_fraction)),
                 k_outward_steps_min,
                 k_outward_steps_max);
  return {.origin = {axis.entrance.x - axis.dir_x * float(outward),
                     axis.entrance.z - axis.dir_z * float(outward)},
          .dir_x = axis.dir_x,
          .dir_z = axis.dir_z,
          .span = float(outward + inward - 1),
          .outward_span = float(outward),
          .entry_width =
              hill_entry_half_width_cells({.half_width = m_landform.crown_radius_x,
                                           .half_depth = m_landform.crown_radius_z,
                                           .height = m_landform.height},
                                          entrance_radius,
                                          m_campaign_scale)};
}

void HillStamp::carve_entrance(const EntranceCluster& entrance) {
  const int entrance_x = int(std::round(entrance.center.x));
  const int entrance_z = int(std::round(entrance.center.z));
  if (!m_layers.in_bounds(entrance_x, entrance_z)) {
    return;
  }
  const int entrance_idx = m_layers.index_at(entrance_x, entrance_z);
  m_layers.hill_entrances[entrance_idx] = true;
  m_entrance_cells.push_back(entrance_idx);
  if (m_layers.types[entrance_idx] != TerrainType::Mountain) {
    open_cell(entrance_idx);
    m_layers.hill_walkable[entrance_idx] = true;
    m_layers.heights[entrance_idx] = std::max(m_layers.heights[entrance_idx], 0.0F);
  }

  const auto axis = locate_ramp_axis({float(entrance_x), float(entrance_z)});
  if (!axis.has_value()) {
    return;
  }
  const RampLayout ramp = measure_ramp(*axis, entrance.radius);
  const HillShapePoint head = ramp.point_at(ramp.span);
  m_layers.entrance_centerlines.push_back(
      {m_layers.to_world(ramp.origin), m_layers.to_world(head)});

  const float widest = std::max(1.0F,
                                ramp.entry_width * k_hill_entry_base_width_scale *
                                    (1.0F + k_hill_entry_mouth_flare_strength));
  const float reach =
      widest +
      std::max(k_ramp_side_run_cells, m_landform.height * k_embankment_run_per_metre) +
      1.0F;
  m_layers.cells_between(ramp.origin, head, reach, reach).for_each([&](int x, int z) {
    const int idx = m_layers.index_at(x, z);
    if (m_layers.types[idx] == TerrainType::Mountain) {
      return;
    }
    if (const auto cell = sample_ramp_cell(ramp, {float(x), float(z)})) {
      apply_ramp_cell(*cell, idx);
    }
  });
}

auto HillStamp::sample_ramp_cell(const RampLayout& ramp,
                                 HillShapePoint grid) const -> std::optional<RampCell> {
  const float rel_x = grid.x - ramp.origin.x;
  const float rel_z = grid.z - ramp.origin.z;
  const float along = rel_x * ramp.dir_x + rel_z * ramp.dir_z;
  if (along < -0.5F || along > ramp.span + 0.5F) {
    return std::nullopt;
  }

  const float step = std::clamp(along, 0.0F, ramp.span);
  const bool is_outward = step < ramp.outward_span;
  const float progress = step / ramp.span;
  const float climb = smootherstep(progress);
  const float center_height =
      m_landform.height * std::pow(climb, k_ramp_steepness_exponent);

  const float width_scale =
      (1.0F - climb) * k_hill_entry_base_width_scale + climb * k_ramp_top_width_scale;
  const float flare = 1.0F + k_hill_entry_mouth_flare_strength * mouth_openness(climb);
  const float apron_taper =
      is_outward ? 0.82F + 0.18F * smootherstep(step / ramp.outward_span) : 1.0F;
  const float half_width = std::max(
      1.0F, std::max(1.0F, ramp.entry_width * width_scale * flare) * apron_taper);

  const float across = std::abs(rel_z * ramp.dir_x - rel_x * ramp.dir_z);
  const float side_run =
      std::max(k_ramp_side_run_cells, center_height * k_embankment_run_per_metre);
  return RampCell{.across = across,
                  .half_width = half_width,
                  .edge = smoothstep(half_width * 0.16F, half_width + side_run, across),
                  .progress = progress,
                  .climb = climb,
                  .center_height = center_height,
                  .builds_apron =
                      is_outward || distances_at(ramp.point_at(step)).outer > 1.0F};
}

void HillStamp::apply_ramp_cell(const RampCell& cell, int idx) {
  if (cell.across <= std::max(k_hill_entry_min_half_width_cells, cell.half_width)) {
    open_cell(idx);
    m_layers.hill_entrances[idx] = true;
  }

  const float core = 1.0F - cell.edge;
  const float lower_ramp = 1.0F - smoothstep(0.58F, 0.95F, cell.climb);
  const float bowl = std::pow(cell.edge, k_ramp_bowl_exponent);
  const float graded = (1.0F - bowl) * (m_ctx.base_heights[idx] + cell.center_height) +
                       bowl * m_layers.heights[idx];
  const float mouth_soften = k_mouth_soften_strength * smoothstep(0.22F, 0.82F, core) *
                             mouth_openness(cell.climb) * (1.0F - cell.climb);
  const float floor_flatten =
      k_floor_flatten_strength * std::pow(core, 4.0F) * (0.35F + 0.65F * lower_ramp);
  const float apron_blend =
      cell.builds_apron ? smoothstep(0.48F, 0.88F, cell.progress) : 1.0F;
  const float shoulder_raise = k_shoulder_raise_strength *
                               smoothstep(0.16F, 0.46F, core) *
                               (1.0F - smoothstep(0.60F, 0.90F, core)) *
                               (0.25F + 0.75F * lower_ramp) * apron_blend;
  const float target =
      graded + m_landform.height * (shoulder_raise - mouth_soften - floor_flatten);
  m_layers.heights[idx] = std::max({target, 0.0F, m_ground_before_hill[idx]});
}

} // namespace Game::Map::terrain_build
