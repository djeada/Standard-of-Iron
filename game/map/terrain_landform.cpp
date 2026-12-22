#include "terrain_landform.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "terrain_erosion.h"
#include "terrain_noise.h"

namespace Game::Map::Landform {

namespace {

auto smoothstep01(float value) -> float {
  value = std::clamp(value, 0.0F, 1.0F);
  return value * value * (3.0F - 2.0F * value);
}

auto signed_fbm(float x, float z, std::uint32_t seed, int octaves = 4) -> float {
  return fbm_noise(x, z, seed, octaves) * 2.0F - 1.0F;
}

auto organic_ellipse(float x,
                     float z,
                     float radius_x,
                     float radius_z,
                     float phase,
                     float roughness,
                     std::uint32_t seed) -> float {
  radius_x = std::max(radius_x, 0.001F);
  radius_z = std::max(radius_z, 0.001F);

  const float warp_scale = 1.0F / std::max(std::min(radius_x, radius_z), 1.0F);
  const float warp_x =
      signed_fbm(
          x * warp_scale * 0.72F, z * warp_scale * 0.72F, seed ^ 0xB71D4E29U, 3) *
      radius_x * roughness * 0.20F;
  const float warp_z = signed_fbm(x * warp_scale * 0.72F + 17.3F,
                                  z * warp_scale * 0.72F - 9.1F,
                                  seed ^ 0x5C93A167U,
                                  3) *
                       radius_z * roughness * 0.20F;

  const float nx = (x + warp_x) / radius_x;
  const float nz = (z + warp_z) / radius_z;
  const float angle = std::atan2(nz, nx);
  const float boundary =
      std::clamp(1.0F + std::sin(angle * 2.0F + phase) * roughness * 0.35F +
                     std::sin(angle * 3.0F - phase * 1.31F) * roughness * 0.28F +
                     std::sin(angle * 5.0F + phase * 0.73F) * roughness * 0.20F +
                     signed_fbm(std::cos(angle) * 1.7F + phase,
                                std::sin(angle) * 1.7F - phase,
                                seed ^ 0x91E10DA5U,
                                3) *
                         roughness * 0.17F,
                 1.0F - roughness,
                 1.0F + roughness);
  return std::hypot(nx, nz) / boundary;
}

auto organic_spine_boundary(float along_cells,
                            float side,
                            float phase,
                            float roughness,
                            std::uint32_t seed) -> float {
  const float s = along_cells * 0.16F;
  return std::clamp(
      1.0F + std::sin(s + phase) * roughness * 0.30F +
          std::sin(s * 1.73F - phase * 1.31F) * roughness * 0.24F +
          signed_fbm(
              s * 0.61F + phase, side * 3.17F - phase * 0.41F, seed ^ 0x91E10DA5U, 3) *
              roughness * 0.26F,
      1.0F - roughness,
      1.0F + roughness);
}

auto smooth_union_distance(float a, float b, float blend) -> float {
  const float width = std::max(blend, 0.001F);
  const float h = std::clamp(0.5F + 0.5F * (b - a) / width, 0.0F, 1.0F);
  return b * (1.0F - h) + a * h - width * h * (1.0F - h);
}

auto outline_warp(HillShapePoint domain, std::uint32_t seed) -> HillShapePoint {
  return {signed_fbm(domain.x * 0.75F, domain.z * 0.75F, seed ^ 0x243F6A88U),
          signed_fbm(
              domain.x * 0.75F + 11.0F, domain.z * 0.75F - 7.0F, seed ^ 0x85A308D3U)};
}

auto mask_distances(HillShapePoint local, const HillConfig& config) -> HillDistances {
  const float inset = std::max(config.shape.mask_inset, 0.5F);
  const auto distance_at = [&](float dx, float dz) {
    return hill_shape_mask_distance(local.x + dx, local.z + dz, config.shape);
  };
  const float beyond = distance_at(0.0F, 0.0F) / inset;
  return {.outer = 1.0F + beyond,
          .crown = 2.0F + beyond,
          .domain = {local.x / inset, local.z / inset},
          .uphill = {distance_at(-0.5F, 0.0F) - distance_at(0.5F, 0.0F),
                     distance_at(0.0F, -0.5F) - distance_at(0.0F, 0.5F)}};
}

auto spine_distances(HillShapePoint local, const HillConfig& config) -> HillDistances {
  const HillShapeGeometry& shape = config.shape;
  const float thickness = std::max(shape.half_thickness, 0.5F);
  const float scale = 1.0F / std::max(thickness, 1.0F);
  const HillShapePoint domain{local.x * scale, local.z * scale};
  const HillShapePoint warp = outline_warp(domain, config.seed);
  const float warp_strength = thickness * (config.rounded_crown ? 0.170F : 0.110F);
  const HillSpineSample spine = sample_hill_spine(
      local.x + warp.x * warp_strength, local.z + warp.z * warp_strength, shape);

  const float along_cells = spine.along * shape.total_length;
  const float outer_boundary =
      organic_spine_boundary(along_cells,
                             spine.side,
                             config.phase,
                             config.rounded_crown ? 0.28F : 0.13F,
                             config.seed);
  const float crown_ratio = std::clamp(config.crown_radius_x / thickness, 0.05F, 0.94F);
  const float crown_boundary =
      organic_spine_boundary(along_cells,
                             spine.side,
                             config.phase + 0.10F,
                             config.rounded_crown ? 0.19F : 0.07F,
                             config.seed ^ 0x13198A2EU);
  const auto relative_distance = [&](float boundary) {
    return spine.distance / std::max(spine.half_thickness * boundary, 0.001F);
  };
  return {.outer = relative_distance(outer_boundary),
          .crown = relative_distance(crown_ratio * crown_boundary),
          .domain = domain,
          .uphill = {spine.nearest_x - local.x - warp.x * warp_strength,
                     spine.nearest_z - local.z - warp.z * warp_strength}};
}

auto blob_distances(HillShapePoint local, const HillConfig& config) -> HillDistances {
  const float min_radius =
      std::max(std::min(config.outer_radius_x, config.outer_radius_z), 1.0F);
  const float scale = 1.0F / min_radius;
  const HillShapePoint domain{local.x * scale, local.z * scale};
  const HillShapePoint warp = outline_warp(domain, config.seed);
  const float warp_strength = config.rounded_crown ? 0.085F : 0.055F;
  const float x = local.x + warp.x * config.outer_radius_x * warp_strength;
  const float z = local.z + warp.z * config.outer_radius_z * warp_strength;

  float outer = organic_ellipse(x,
                                z,
                                config.outer_radius_x,
                                config.outer_radius_z,
                                config.phase,
                                config.rounded_crown ? 0.34F : 0.16F,
                                config.seed);
  const float crown_shift_x =
      signed_fbm(config.phase, 0.37F, config.seed ^ 0x27D4EB2FU, 3) *
      std::max(config.outer_radius_x - config.crown_radius_x, 0.0F) * 0.22F;
  const float crown_shift_z =
      signed_fbm(-0.61F, config.phase, config.seed ^ 0x165667B1U, 3) *
      std::max(config.outer_radius_z - config.crown_radius_z, 0.0F) * 0.22F;
  float crown = organic_ellipse(x - crown_shift_x,
                                z - crown_shift_z,
                                config.crown_radius_x,
                                config.crown_radius_z,
                                config.phase + 0.10F,
                                config.rounded_crown ? 0.21F : 0.075F,
                                config.seed ^ 0x13198A2EU);
  if (!config.rounded_crown) {

    const float authored_crown =
        std::hypot(local.x / std::max(config.crown_radius_x, 0.001F),
                   local.z / std::max(config.crown_radius_z, 0.001F));
    crown = std::min(crown, authored_crown);
  }
  if (config.rounded_crown) {

    const float side =
        signed_fbm(config.phase, -0.83F, config.seed ^ 0x9E3779B9U, 3) >= 0.0F ? 1.0F
                                                                               : -1.0F;
    const float lobe_x = side * config.outer_radius_x * 0.20F;
    const float lobe_z =
        signed_fbm(-1.17F, config.phase, config.seed ^ 0xBB67AE85U, 3) *
        config.outer_radius_z * 0.12F;
    const float outer_lobe = organic_ellipse(x - lobe_x,
                                             z - lobe_z,
                                             config.outer_radius_x * 0.79F,
                                             config.outer_radius_z * 0.82F,
                                             config.phase - 0.37F,
                                             0.30F,
                                             config.seed ^ 0x3C6EF372U);
    const float crown_lobe = organic_ellipse(x - lobe_x * 0.72F - crown_shift_x,
                                             z - lobe_z * 0.72F - crown_shift_z,
                                             config.crown_radius_x * 0.82F,
                                             config.crown_radius_z * 0.84F,
                                             config.phase - 0.23F,
                                             0.18F,
                                             config.seed ^ 0xA54FF53AU);
    outer = smooth_union_distance(outer, outer_lobe, 0.11F);
    crown = smooth_union_distance(crown, crown_lobe, 0.09F);
  }
  return {.outer = outer,
          .crown = crown,
          .domain = domain,
          .uphill = {-x / (config.outer_radius_x * config.outer_radius_x),
                     -z / (config.outer_radius_z * config.outer_radius_z)}};
}

constexpr float k_hill_gully_depth = 0.13F;
constexpr float k_hill_gully_width_per_metre = 1.7F;
constexpr float k_hill_gully_min_cells = 6.0F;
constexpr float k_hill_gully_max_cells = 22.0F;

constexpr float k_mountain_gully_depth = 0.18F;
constexpr float k_ridge_rounding_cells = 2.4F;
constexpr float k_gully_head_share = 0.38F;
constexpr float k_gully_width_share = 0.85F;

// 1 on the middle of the footprint, 0 at its foot, negative outside.
auto mountain_foot_distance(HillShapePoint local,
                            const MountainConfig& config) -> float {
  return 1.0F - organic_ellipse(local.x,
                                local.z,
                                std::max(config.ridge_radius, 1.0F),
                                std::max(config.slope_radius, 1.0F),
                                config.phase,
                                0.31F,
                                config.seed ^ 0x4F1BBCDCU);
}

struct Massif {
  float height;
  // 0 at the foot, 1 on the ridge line.
  float climb;
};

// The mountain before the rain: faces falling evenly from a wandering ridge line
// of peaks and saddles to the foot of the slope.
auto mountain_massif(HillShapePoint local, const MountainConfig& config) -> Massif {
  const float foot_distance = std::max(mountain_foot_distance(local, config), 0.0F);
  const float along = local.x / std::max(config.ridge_radius, 1.0F);
  const float across = local.z / std::max(config.slope_radius, 1.0F);
  const float ridge_line =
      std::sin(along * 3.1F + config.phase) * 0.13F +
      signed_fbm(along * 1.7F + config.phase, config.phase * 0.31F, config.seed, 3) *
          0.12F;
  const float ridge_rounding =
      k_ridge_rounding_cells / std::max(config.slope_radius, 1.0F);
  const float ridge_distance =
      std::hypot(across - ridge_line, ridge_rounding) - ridge_rounding;
  const float face = foot_distance / std::max(foot_distance + ridge_distance, 1.0e-4F);

  const float peaks =
      0.5F +
      0.5F *
          std::sin(along * 7.4F + config.phase * 1.7F +
                   signed_fbm(along * 2.4F, config.phase, config.seed ^ 0xA4093822U) *
                       1.6F);
  const float ridge_height = (0.62F + 0.38F * smoothstep01(peaks)) *
                             std::pow(std::max(1.0F - std::abs(along), 0.0F), 0.38F);
  return {.height = std::pow(face, 1.18F) * ridge_height, .climb = face};
}

} // namespace

auto hill_distances(HillShapePoint local, const HillConfig& config) -> HillDistances {
  if (config.shape.is_mask()) {
    return mask_distances(local, config);
  }
  if (config.shape.is_spine()) {
    return spine_distances(local, config);
  }
  return blob_distances(local, config);
}

auto hill_elevation(HillShapePoint local,
                    const HillDistances& distances,
                    const HillConfig& config) -> float {
  const float slope_band = std::max(distances.crown - distances.outer, 0.08F);
  const float slope_position =
      std::clamp((1.0F - distances.outer) / slope_band, 0.0F, 1.0F);
  const float lower_slope = std::pow(slope_position, 1.28F);
  const float upper_slope = 1.0F - std::pow(1.0F - slope_position, 1.38F);
  const float shoulder_blend = smoothstep01((slope_position - 0.42F) / 0.36F);
  float elevation =
      (lower_slope * (1.0F - shoulder_blend) + upper_slope * shoulder_blend) * 0.94F;

  const float mid_slope = 4.0F * elevation * (1.0F - elevation);
  const float uphill =
      std::max(std::hypot(distances.uphill.x, distances.uphill.z), 1.0e-5F);
  const float gullies = Erosion::gully_relief(
      {.x = local.x,
       .z = local.z,
       .gradient_x = distances.uphill.x / uphill,
       .gradient_z = distances.uphill.z / uphill,
       .prominence = slope_position * 2.0F - 1.0F},
      {.widest_cells = std::clamp(config.height * k_hill_gully_width_per_metre,
                                  k_hill_gully_min_cells,
                                  k_hill_gully_max_cells),
       .seed = config.seed ^ 0x03707344U});
  // The toe keeps its line, so a small hill does not lose its footprint.
  elevation +=
      gullies * mid_slope * k_hill_gully_depth * smoothstep01(slope_position / 0.45F);

  const float weathering = signed_fbm(distances.domain.x * 3.1F + config.phase,
                                      distances.domain.z * 3.1F - config.phase,
                                      config.seed ^ 0xC2B2AE35U,
                                      4);
  elevation += weathering * mid_slope * 0.022F;

  const float toe = smoothstep01((elevation - 0.04F) / 0.18F) *
                    (1.0F - smoothstep01((elevation - 0.24F) / 0.18F));
  const float sediment = (0.55F + 0.45F * value_noise(distances.domain.x * 4.0F,
                                                      distances.domain.z * 4.0F,
                                                      config.seed ^ 0xA4093822U)) *
                         toe * 0.055F;
  elevation = std::clamp(elevation + sediment, 0.0F, 1.0F);
  if (distances.crown <= 1.0F) {
    const float summit_core = smoothstep01((1.0F - distances.crown) / 0.22F);
    elevation = config.rounded_crown ? 0.94F + 0.06F * summit_core : 1.0F;
  }
  return elevation;
}

auto sample_mountain(HillShapePoint local, const MountainConfig& config) -> float {
  const float foot_distance = mountain_foot_distance(local, config);
  if (foot_distance <= 0.0F) {
    return 0.0F;
  }
  constexpr float k_probe_cells = 0.75F;
  const auto massif_at = [&](float dx, float dz) {
    return mountain_massif({local.x + dx, local.z + dz}, config);
  };
  const Massif massif = massif_at(0.0F, 0.0F);
  const float rise = config.height_cells / k_probe_cells;
  const float relief = Erosion::gully_relief(
      {.x = local.x,
       .z = local.z,
       .gradient_x = (massif_at(k_probe_cells, 0.0F).height - massif.height) * rise,
       .gradient_z = (massif_at(0.0F, k_probe_cells).height - massif.height) * rise,
       .prominence = std::clamp(massif.height * 2.2F - 1.0F, -1.0F, 1.0F)},
      {.widest_cells =
           std::clamp(config.slope_radius * k_gully_width_share, 8.0F, 36.0F),
       .seed = config.seed ^ 0x369DEA0FU});
  // Gullies from both faces run out below the ridge; carried over it they would
  // cut the crest into blades.
  const float below_ridge = smoothstep01((1.0F - massif.climb) / k_gully_head_share);
  const float gullies = relief * k_mountain_gully_depth * below_ridge *
                        smoothstep01(foot_distance / 0.30F);
  return std::clamp(massif.height + gullies, 0.0F, 1.06F);
}

} // namespace Game::Map::Landform
