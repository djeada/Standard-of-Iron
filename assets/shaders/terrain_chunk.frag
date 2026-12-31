#version 330 core
#include "biome_palette.glsl"
#include "directional_shadows.glsl"
#include "environment_lighting.glsl"
#include "farmland.glsl"
#include "lamplight.glsl"
#include "local_lighting.glsl"
#include "noise.glsl"
#include "shrine_corruption.glsl"
#include "surface_detail.glsl"
#include "terrain_noise.glsl"
#include "visibility_mask.glsl"

in vec3 v_world_pos;
in vec3 v_normal;
in vec2 v_uv;
in float v_vertex_displacement;
in float v_entry_mask;
in float v_feature_foot;
in vec2 v_landform;

layout(location = 0) out vec4 frag_color;

uniform vec3 u_grass_primary, u_grass_secondary, u_grass_dry, u_soil_color;
uniform vec3 u_rock_low, u_rock_high, u_tint;
uniform int u_ground_type;
uniform vec2 u_noise_offset;
uniform float u_tile_size, u_macro_noise_scale, u_detail_noise_scale;
uniform float u_slope_rock_threshold, u_slope_rock_sharpness;
uniform float u_soil_blend_height, u_soil_blend_sharpness;
uniform float u_height_noise_strength, u_height_noise_frequency;
uniform float u_ambient_boost, u_rock_detail_strength;
uniform float u_horizon_dressing;

const float k_soi_terrain_detail_damping = 0.80;
const float k_soi_tuft_shadow = 0.84;
const float k_soi_tuft_light = 1.10;
const float k_soi_sod_amount = 0.30;
const float k_soi_earth_fleck_amount = 0.55;
const float k_soi_terrain_relief_damping = 0.68;
const float k_soi_meadow_drift_strength = 0.60;
const float k_soi_meadow_cured_share = 0.42;
const float k_soi_clump_frequency = 2.6;
const float k_soi_clump_contrast = 0.20;
const float k_soi_clump_hue = 0.16;
const float k_soi_tussock_frequency = 0.78;
const float k_soi_tussock_contrast = 0.11;
const float k_soi_stroke_frequency = 3.4;
const float k_soi_stroke_light = 0.20;
const float k_soi_stroke_dark = 0.13;
const float k_soi_meadow_frequency = 0.030;
const float k_soi_strata_frequency = 0.46;
const float k_soi_unlit_shadow_share = 0.30;
const float k_soi_strata_contrast = 0.34;
const float k_soi_strata_lip = 0.12;
const float k_soi_strata_undercut = 0.26;
const float k_soi_snow_drift_frequency = 0.15;
const float k_soi_snow_drift_relief = 1.25;
const float k_soi_paint_relief = 0.60;
const float k_soi_snow_crust_frequency = 1.3;
const vec3 k_soi_snow_hollow_tone = vec3(0.86, 0.93, 1.05);
const vec3 k_soi_snow_frozen_ground = vec3(0.66, 0.67, 0.68);
const float k_soi_snow_turf_bleach = 0.62;
const vec3 k_soi_snow_shade_tone = vec3(0.80, 0.93, 1.14);
const float k_soi_snow_sparkle = 0.55;
const vec3 k_soi_snow_crag_tone = vec3(0.62, 0.64, 0.68);
const float k_soi_snow_ledge_amount = 0.85;
const float k_soi_snow_cliff_shed = 0.90;
const float k_soi_snow_tuft_burial = 0.82;
const float k_soi_sward_lean = 0.785;
const float k_soi_sward_frequency = 4.65;
const float k_soi_sward_fine_frequency = 7.4;
const float k_soi_sward_light = 0.13;
const float k_soi_sward_dark = 0.18;
const float k_soi_sward_gap = 0.15;
const float k_soi_sward_hue = 0.30;
const float k_soi_sward_fine_amount = 0.50;
const float k_soi_normal_field_curvature_trust = 0.0;
const float k_soi_terrain_hue_scale = 0.042;
const float k_soi_terrain_hue_amount = 0.32;
const float k_soi_terrain_earth_scale = 0.016;
const float k_soi_terrain_earth_amount = 0.44;
const vec3 k_soi_terrain_shade_moss = vec3(0.80, 0.86, 0.85);
const float k_soi_terrain_shade_amount = 0.40;
const float k_soi_forest_floor_amount = 0.80;
const float k_soi_forest_margin_amount = 0.55;
const float k_soi_wall_foot_amount = 0.68;
const float k_soi_yard_amount = 0.78;
const float k_soi_town_ground_amount = 0.95;
const float k_soi_paving_frequency = 2.55;
const float k_soi_paving_relief = 0.55;
const float k_soi_farm_relief = 0.34;
const vec3 k_soi_paving_stone = vec3(0.54, 0.51, 0.46);
const vec3 k_soi_paving_stone_dry = vec3(0.63, 0.58, 0.49);
const vec3 k_soi_town_earth = vec3(0.50, 0.42, 0.31);

// A town is paved with the stone of its own hills: basalt in one, golden sandstone in
// the other. The stone gives the colour, not the brightness.
vec3 soi_quarried(vec3 stone) {
  const vec3 k_luma = vec3(0.2126, 0.7152, 0.0722);
  return mix(stone,
             u_rock_low * (dot(stone, k_luma) / max(dot(u_rock_low, k_luma), 1e-3)),
             0.70);
}
const float k_soi_road_verge_amount = 0.52;
const float k_soi_talus_amount = 0.50;
const vec3 k_soi_terrain_hue_warm = vec3(1.045, 1.018, 0.940);
const vec3 k_soi_terrain_hue_cool = vec3(0.940, 1.015, 1.000);
const float k_soi_cliff_joint = 0.9;
const float k_soi_facet_wander = 1.5;
const float k_soi_facet_relief = 0.46;
const float k_soi_ledge_turf = 0.70;
const float k_soi_flank_turf = 0.85;
const float k_soi_cliff_block_tone = 0.22;
const float k_soi_cliff_start = 0.29;
const float k_soi_cliff_width = 0.07;
const float k_soi_cliff_rock = 0.96;
const float k_soi_cliff_warmth = 0.26;
const vec3 k_soi_cliff_tone = vec3(0.90, 0.87, 0.82);
const float k_soi_mosaic_ragged = 0.16;
const float k_soi_mosaic_clumps = 0.04;
const float k_soi_mosaic_edge_width = 0.115;
const float k_soi_mosaic_straw_edge = 0.543;
const float k_soi_mosaic_deep_edge = 0.426;
const float k_soi_mosaic_bare_edge = 0.610;
const float k_soi_mosaic_straw_amount = 0.50;
const float k_soi_mosaic_deep_amount = 0.85;
const float k_soi_mosaic_bare_amount = 0.65;
const vec3 k_soi_mosaic_straw_tone = vec3(1.01, 0.97, 0.90);
const vec3 k_soi_mosaic_deep_tone = vec3(0.64, 0.78, 0.85);
const float k_soi_mosaic_deep_green = 0.76;
const vec3 k_soi_mosaic_bare_tone = vec3(1.01, 0.97, 0.91);

uniform float u_snow_coverage;
uniform float u_moisture_level;
uniform float u_crack_intensity;
uniform float u_rock_exposure;
uniform float u_grass_saturation;
uniform float u_soil_roughness;
uniform float u_curvature_response;
uniform float u_ridge_response;
uniform float u_gully_response;
uniform vec3 u_snow_color;

uniform float u_soil_foot_height;

uniform int u_has_height_tex;
uniform sampler2D u_height_tex;
uniform int u_has_field_tex;
uniform sampler2D u_field_tex;
uniform int u_has_cover_tex;
uniform sampler2D u_cover_tex;
uniform int u_has_noise_atlas;
uniform sampler2D u_noise_atlas;
uniform sampler2D u_noise_atlas_detail;
uniform int u_has_microdetail;

#ifdef SOI_TERRAIN_BAKED
#define HAS_NOISE_ATLAS true
#define HAS_MICRODETAIL true
#else
#define HAS_NOISE_ATLAS (u_has_noise_atlas == 1)
#define HAS_MICRODETAIL (u_has_microdetail == 1)
#endif
uniform sampler2D u_microdetail;
uniform vec2 u_noise_atlas_world_size;
uniform vec2 u_height_texel_size;
uniform vec2 u_height_uv_scale, u_height_uv_offset;
uniform float u_height_tex_to_world;

uniform float u_screen_toe_mul;
uniform float u_screen_toe_clamp;
uniform vec3 u_camera_pos;

float noise21(vec2 p) {
  return soi_terrain_value_noise_2f7ce8(p);
}

vec2 hash22(vec2 p) {
  return soi_terrain_hash22_5a91c4(p);
}

float gradient_noise(vec2 p) {
  return soi_terrain_gradient_noise_d3b016(p);
}

const float k_soi_microdetail_cells = 32.0;

vec4 micro_sample(vec2 coord) {
  return texture(u_microdetail, coord / k_soi_microdetail_cells);
}

vec4 micro_sample_grad(vec2 coord, vec2 ddx, vec2 ddy) {
  return textureGrad(u_microdetail,
                     coord / k_soi_microdetail_cells,
                     ddx / k_soi_microdetail_cells,
                     ddy / k_soi_microdetail_cells);
}

float gradient_fbm(vec2 p) {
  return soi_terrain_gradient_fbm_7c25da(
      p, SOI_TERRAIN_NOISE_OCTAVES, max(length(fwidth(p)), 1e-6));
}

float gradient_fbm_with_footprint(vec2 p, float footprint) {
  return soi_terrain_gradient_fbm_7c25da(
      p, SOI_TERRAIN_NOISE_OCTAVES, max(footprint, 1e-6));
}

vec2 cellular_distances(vec2 p) {
  return soi_terrain_cellular_distances_9e14b7(p);
}

// One paving stone per cell. xy points across the nearest joint into the stone,
// z is the distance to that joint and w tells the stones apart.
vec4 soi_paving_cells(vec2 p) {
  vec2 cell = floor(p);
  vec2 local = fract(p);
  vec2 first = vec2(8.0);
  vec2 second = vec2(8.0);
  float first_sq = 64.0;
  float second_sq = 64.0;
  vec2 first_cell = cell;
  for (int y = -1; y <= 1; ++y) {
    for (int x = -1; x <= 1; ++x) {
      vec2 offset = vec2(float(x), float(y));
      vec2 to_point = offset + 0.5 + 0.40 * hash22(cell + offset) - local;
      float distance_sq = dot(to_point, to_point);
      if (distance_sq < first_sq) {
        second = first;
        second_sq = first_sq;
        first = to_point;
        first_sq = distance_sq;
        first_cell = cell + offset;
      } else if (distance_sq < second_sq) {
        second = to_point;
        second_sq = distance_sq;
      }
    }
  }
  vec2 between = second - first;
  float span = max(length(between), 1e-4);
  float to_joint = (second_sq - first_sq) / (2.0 * span);
  return vec4(-between / span, to_joint, noise21(first_cell * 1.37 + vec2(19.0, 71.0)));
}

vec2 soi_grass_clump(vec2 p) {
  vec2 cell = floor(p);
  vec2 local = fract(p);
  float weight_sum = 0.0;
  float tone_sum = 0.0;
  float cover = 0.0;
  for (int y = -1; y <= 1; ++y) {
    for (int x = -1; x <= 1; ++x) {
      vec2 offset = vec2(float(x), float(y));
      vec2 jitter = hash22(cell + offset);
      float reach = 0.52 + 0.16 * jitter.y;
      float d = length(offset + 0.5 + 0.42 * jitter - local) / reach;
      float w = 1.0 - smoothstep(0.25, 1.0, d);
      float tone = fract(sin(dot(cell + offset, vec2(41.3, 289.1))) * 43758.5453);
      weight_sum += w;
      tone_sum += w * tone;
      cover = max(cover, w);
    }
  }
  return vec2(weight_sum > 1e-4 ? tone_sum / weight_sum : 0.5, cover);
}

vec2 soi_grass_strokes(vec2 p) {
  vec2 cell = floor(p);
  vec2 local = fract(p);
  float best = 0.0;
  float tone = 0.5;
  for (int y = -1; y <= 1; ++y) {
    for (int x = -1; x <= 1; ++x) {
      vec2 offset = vec2(float(x), float(y));
      vec2 jitter = hash22(cell + offset);
      float angle = 1.20 + 0.60 * jitter.x;
      vec2 along = vec2(cos(angle), sin(angle));
      float half_length = 0.30 + 0.12 * jitter.y;
      vec2 q = local - (offset + 0.5 + 0.40 * jitter);
      float t = clamp(dot(q, along), -half_length, half_length);
      float mask = 1.0 - smoothstep(0.030, 0.095, length(q - along * t));
      mask *= 1.0 - 0.7 * smoothstep(half_length * 0.45, half_length, abs(t));
      if (mask > best) {
        best = mask;
        tone = fract(sin(dot(cell + offset, vec2(12.9898, 78.233))) * 43758.5453);
      }
    }
  }
  return vec2(best, tone);
}

struct PaintedSward {
  float tone;
  float cover;
  float variety;
};

PaintedSward soi_painted_sward(vec2 p, float softness, float sparsity) {
  vec2 cell = floor(p);
  vec2 local = fract(p);
  PaintedSward sward = PaintedSward(0.0, 0.0, 0.5);
  float best_rank = 0.0;
  for (int y = -1; y <= 1; ++y) {
    for (int x = -1; x <= 1; ++x) {
      vec2 offset = vec2(float(x), float(y));
      float seed = fract(sin(dot(cell + offset, vec2(41.3, 289.1))) * 43758.5453);
      if (seed < mix(0.05, 0.20, sparsity)) {
        continue;
      }

      vec2 jitter = hash22(cell + offset);
      float angle = k_soi_sward_lean + 1.15 * jitter.x;
      vec2 up = vec2(cos(angle), sin(angle));
      vec2 side = vec2(-up.y, up.x);
      float reach = 0.48 + 0.62 * fract(seed * 3.17);
      vec2 q = local - (offset + 0.5 + 0.46 * jitter - up * reach * 0.42);
      float t = dot(q, up) / reach;
      if (t < -0.05 || t > 1.02) {
        continue;
      }
      float across = dot(q, side);
      float spread = (0.38 + 0.24 * fract(seed * 7.31)) * mix(1.0, 0.88, sparsity);
      float fan = spread * (0.14 + 0.86 * pow(clamp(t, 0.0, 1.0), 0.72));
      float u = across / max(fan, 1e-4);
      if (abs(u) > 1.0) {
        continue;
      }
      float blade_count = 4.0 + floor(fract(seed * 5.93) * 3.0);
      float blade_position = (u * 0.5 + 0.5) * blade_count;
      float blade_id = floor(blade_position);
      float blade_seed = fract(sin(blade_id * 17.17 + seed * 91.7) * 43758.5453);
      float centre = 1.0 - abs((blade_id + 0.5) / blade_count * 2.0 - 1.0);
      float blade_length = mix(0.62, 1.0, blade_seed) * mix(0.78, 1.0, centre);
      float blade_t = t / blade_length;
      // Taper from the base to avoid broad, petal-shaped stamps at eye level.
      float blade_half = mix(0.43, 0.035, smoothstep(0.12, 1.0, blade_t));
      float blade_soft =
          clamp(softness * blade_count / max(2.0 * fan, 1e-4), 0.04, 0.5);
      // Filter both sides of each tapered blade. A fixed coverage test makes
      // the tips blink in and out even when the camera barely moves.
      float across_blade = abs(fract(blade_position) - 0.5);
      float inside = smoothstep(-blade_soft, blade_soft, blade_half - across_blade) -
                     smoothstep(-blade_soft, blade_soft, -blade_half - across_blade);
      inside *= smoothstep(-0.04, 0.04, t) * (1.0 - smoothstep(0.85, 1.0, blade_t));
      float rank = inside * (0.7 + 0.3 * seed);
      if (rank > best_rank) {
        best_rank = rank;
        sward.tone = clamp(mix(-1.0, 1.0, smoothstep(0.02, 0.92, blade_t)) +
                               (blade_seed - 0.5) * 0.5,
                           -1.0,
                           1.0);
        sward.cover = inside;
        sward.variety = fract(seed * 13.7);
      }
    }
  }
  return sward;
}

float ecology_noise(vec2 p) {
  return (HAS_MICRODETAIL) ? micro_sample(p).g : gradient_fbm(p);
}

float curvature_from_normal_field(vec3 shading_normal) {
  vec3 dpdx = dFdx(v_world_pos);
  vec3 dpdy = dFdy(v_world_pos);
  float span_x = max(length(dpdx), 1e-4);
  float span_y = max(length(dpdy), 1e-4);
  vec3 dndx = dFdx(shading_normal);
  vec3 dndy = dFdy(shading_normal);
  float curve_x = dot(dndx, dpdx / span_x) / span_x;
  float curve_y = dot(dndy, dpdy / span_y) / span_y;
  return -0.5 * (curve_x + curve_y);
}

float compute_curvature() {
  if (u_has_height_tex != 1) {
    return 0.0;
  }
  vec2 uv = v_world_pos.xz * u_height_uv_scale + u_height_uv_offset;
  vec2 du = vec2(u_height_texel_size.x * 2.0, 0.0);
  vec2 dv = vec2(0.0, u_height_texel_size.y * 2.0);
  float center = texture(u_height_tex, uv).r * u_height_tex_to_world;
  float left = texture(u_height_tex, uv - du).r * u_height_tex_to_world;
  float right = texture(u_height_tex, uv + du).r * u_height_tex_to_world;
  float down = texture(u_height_tex, uv - dv).r * u_height_tex_to_world;
  float up = texture(u_height_tex, uv + dv).r * u_height_tex_to_world;
  vec2 world_span = abs(vec2(du.x, dv.y) / max(abs(u_height_uv_scale), vec2(1e-6)));
  float curve_x =
      (left + right - 2.0 * center) / max(world_span.x * world_span.x, 1e-5);
  float curve_z = (down + up - 2.0 * center) / max(world_span.y * world_span.y, 1e-5);
  return 0.5 * (curve_x + curve_z);
}

vec3 geom_normal() {
  vec3 dx = dFdx(v_world_pos);
  vec3 dy = dFdy(v_world_pos);
  vec3 n = cross(dx, dy);
  float length_sq = dot(n, n);
  if (!(length_sq > 1e-12)) {
    return normalize(v_normal);
  }
  n *= inversesqrt(length_sq);
  return (dot(n, v_normal) < 0.0) ? -n : n;
}

const float k_soi_band_epsilon = 0.001;
const float k_soi_rock_epsilon = 0.002;

float band_limit(float texels_per_pixel, float frequency) {
  return 1.0 - smoothstep(0.30, 0.85, texels_per_pixel * frequency);
}

struct RockProjection {
  vec2 coord;
  // World directions the two coordinates run in.
  vec3 axis_u;
  vec3 axis_v;
  // Stones per metre: taller than wide on a face, even on the level.
  vec2 facet_frequency;
  vec2 ddx;
  vec2 ddy;
  vec2 across;
  vec2 down;
};

// Derivatives must be captured before branching on the selected cliff faces.
float rock_footprint_size(RockProjection projection) {
  return max(length(abs(projection.ddx) + abs(projection.ddy)), 1e-5);
}

vec3 relief_octave(RockProjection projection,
                   vec2 offset,
                   float frequency,
                   float step_size) {
  vec2 coord = projection.coord + offset;
  float footprint = rock_footprint_size(projection);
  float fade = band_limit(footprint, frequency);

  if (HAS_MICRODETAIL) {
    return vec3(micro_sample_grad(coord * frequency,
                                  projection.ddx * frequency,
                                  projection.ddy * frequency)
                        .ba *
                    frequency,
                fade);
  }
  if (fade <= k_soi_band_epsilon) {
    return vec3(0.0);
  }
  float h0 = gradient_noise(coord * frequency);
  float hx = gradient_noise((coord + vec2(step_size, 0.0)) * frequency);
  float hz = gradient_noise((coord + vec2(0.0, step_size)) * frequency);
  return vec3(vec2(hx - h0, hz - h0) / step_size, fade);
}

float sample_height(vec2 uv) {
  return texture(u_height_tex, uv).r * u_height_tex_to_world;
}

vec2 uv_to_world(vec2 duv) {
  return duv / max(abs(u_height_uv_scale), vec2(1e-6));
}

vec3 heightmap_normal(vec2 uv) {

  const float normal_span = 2.0;
  vec2 du = vec2(u_height_texel_size.x * normal_span, 0.0);
  vec2 dv = vec2(0.0, u_height_texel_size.y * normal_span);

  float h_l = sample_height(uv - du);
  float h_r = sample_height(uv + du);
  float h_d = sample_height(uv - dv);
  float h_u = sample_height(uv + dv);

  float dx_w = max(1e-6, abs(uv_to_world(du).x));
  float dz_w = max(1e-6, abs(uv_to_world(dv).y));

  float dhdx = (h_r - h_l) / (2.0 * dx_w);
  float dhdz = (h_u - h_d) / (2.0 * dz_w);

  return normalize(vec3(-dhdx, 1.0, -dhdz));
}

const vec2 k_openness_directions[6] = vec2[6](vec2(1.0, 0.0),
                                              vec2(0.5, 0.866),
                                              vec2(-0.5, 0.866),
                                              vec2(-1.0, 0.0),
                                              vec2(-0.5, -0.866),
                                              vec2(0.5, -0.866));
const float k_openness_radii[3] = float[3](1.5, 4.0, 9.0);

float terrain_sky_openness(vec2 uv, float center_height) {
  float horizon_sum = 0.0;
  for (int direction = 0; direction < 6; ++direction) {
    float highest_tangent = 0.0;
    for (int ring = 0; ring < 3; ++ring) {
      vec2 step_uv = k_openness_directions[direction] * u_height_texel_size *
                     k_openness_radii[ring];
      float span = max(length(uv_to_world(step_uv)), 1e-3);
      highest_tangent =
          max(highest_tangent, (sample_height(uv + step_uv) - center_height) / span);
    }

    horizon_sum +=
        highest_tangent * inversesqrt(highest_tangent * highest_tangent + 1.0);
  }
  return clamp(1.0 - horizon_sum / 6.0, 0.0, 1.0);
}

#include "ground_readability.glsl"
#include "ground_shade.glsl"

// The sward seen from a hill: slope, tone and height of its clumps. Two lays of the
// same surface, turned against each other, take turns over the country, so that
// neither shows its repeat.
const float k_soi_clump_mean = 0.28;
const vec4 k_soi_level_sward = vec4(0.0, 0.0, 0.0, k_soi_clump_mean);

#if SOI_SURFACE_DETAIL
vec4 meadow_clumps(SoiPlace at, float turn_taking) {
  const mat2 k_turn = mat2(0.544, 0.839, -0.839, 0.544);
  const float k_near = 1.0 / 8.6;
  const float k_far = 1.0 / 11.9;
  vec2 dx = at.dx.xz;
  vec2 dy = at.dy.xz;
  vec4 one = soi_surface_texel(
      vec3(at.position.xz * k_near, k_surface_meadow), dx * k_near, dy * k_near);
  vec4 other =
      soi_surface_texel(vec3(k_turn * at.position.xz * k_far, k_surface_meadow),
                        k_turn * dx * k_far,
                        k_turn * dy * k_far);
  float share = smoothstep(0.40, 0.60, turn_taking + (other.a - one.a) * 0.35);
  vec2 slope =
      mix(one.gb * 2.0 - 1.0, transpose(k_turn) * (other.gb * 2.0 - 1.0), share);
  return vec4(
      slope, (mix(one.r, other.r, share) - 0.5) * 2.0, mix(one.a, other.a, share));
}

// Small flowers in drifts, one kind to a stretch of country. Never red: scattered red
// reads as blood. They belong to the walker: from the height of command they are only
// specks that hide the soldiers, so they are gone before they are smaller than a pixel.
vec4 meadow_flowers(vec2 p, float pixel, float amount) {
  const float k_spacing = 0.21;
  amount *= 1.0 - smoothstep(0.012, 0.030, pixel);
  if (amount <= 0.01) {
    return vec4(0.0);
  }
  float drift = micro_sample(p * 0.055 + vec2(12.0, -37.0)).g +
                0.5 * micro_sample(p * 0.31 + vec2(3.0, 91.0)).g;
  float plenty = amount * smoothstep(0.04, 0.52, drift);
  if (plenty <= 0.01) {
    return vec4(0.0);
  }
  vec2 cell = floor(p / k_spacing);
  vec2 scatter = hash22(cell);
  float dice = fract(sin(dot(cell, vec2(41.3, 289.1))) * 43758.5453);
  if (dice > plenty * 0.42) {
    return vec4(0.0);
  }
  // A flower is no larger than a coin.
  float radius = 0.020 + 0.018 * fract(dice * 91.7);
  float spread = max(radius, 0.42 * pixel);
  float away = length(p - (cell + 0.5 + 0.30 * scatter) * k_spacing);
  float cover = (1.0 - smoothstep(spread - 0.5 * pixel, spread + 0.5 * pixel, away)) *
                min(1.0, 2.4 * radius / spread);
  float kind = micro_sample(p * 0.021 + vec2(-71.0, 5.0)).g + 0.22 * scatter.x;
  vec3 color = kind < -0.10  ? vec3(0.62, 0.50, 0.78)
               : kind < 0.10 ? vec3(0.95, 0.92, 0.82)
                             : vec3(0.95, 0.80, 0.28);
  return vec4(color, cover * 0.85);
}
#endif

// A soft change of cover that the clumps break up: what is `amount` where the ground
// is level comes first where `favour` is high and last where it is low.
float broken_edge(float amount, float favour) {
  return smoothstep(0.34, 0.66, amount + favour) * smoothstep(0.0, 0.12, amount);
}

struct RockPattern {
  vec3 facet_tilt;
  float facet_tone;
  float fracture;
  float chipping;
  float detail;
  float grain;
  float bedding;
  float streak;
  float scrub;
};

const float k_soi_projection_epsilon = 0.12;

vec3 relief_field(RockProjection projection) {
  vec3 coarse = relief_octave(projection, vec2(-17.0, 8.0), 1.40, 0.10);
#if SOI_SURFACE_DETAIL
  vec3 mid = relief_octave(projection, vec2(31.0, -19.0), 4.30, 0.033);
  vec3 fine = relief_octave(projection, vec2(-9.0, 44.0), 12.50, 0.011);
#else
  vec3 mid = vec3(0.0);
  vec3 fine = vec3(0.0);
#endif
  return vec3(coarse.xy * (0.30 * coarse.z) + mid.xy * (0.20 * mid.z) +
                  fine.xy * (0.11 * fine.z),
              0.30 * coarse.z + 0.20 * mid.z + 0.11 * fine.z);
}

RockProjection
level_rock_projection(vec2 coord, vec2 across, vec2 down, vec2 dx, vec2 dy) {
  return RockProjection(coord,
                        vec3(1.0, 0.0, 0.0),
                        vec3(0.0, 0.0, 1.0),
                        vec2(0.30),
                        dx,
                        dy,
                        across,
                        down);
}

RockProjection upright_rock_projection(vec2 coord, vec3 axis_u) {
  return RockProjection(coord,
                        axis_u,
                        vec3(0.0, 1.0, 0.0),
                        vec2(0.36, 0.22),
                        dFdx(coord),
                        dFdy(coord),
                        vec2(1.0, 0.0),
                        vec2(0.0, 1.0));
}

struct RockFacet {
  vec2 tilt;
  float tone;
  float seam;
};

// One chiselled plane of a broken rock face: which way it leans, how light its
// stone is, and how close the point lies to the break with its neighbour.
RockFacet rock_facet(vec2 p) {
  vec2 cell = floor(p);
  vec2 inside = p - cell;
  float nearest = 8.0;
  float second = 8.0;
  vec2 stone = cell;
  for (int z = -1; z <= 1; ++z) {
    for (int x = -1; x <= 1; ++x) {
      vec2 offset = vec2(float(x), float(z));
      float reach = length(offset + 0.5 + 0.46 * hash22(cell + offset) - inside);
      second = min(second, max(reach, nearest));
      stone = reach < nearest ? cell + offset : stone;
      nearest = min(nearest, reach);
    }
  }
  return RockFacet(hash22(stone + vec2(37.0, -11.0)),
                   0.5 + 0.5 * hash22(stone + vec2(-5.0, 71.0)).x,
                   1.0 - smoothstep(0.02, 0.11, second - nearest));
}

RockPattern rock_pattern_zero() {
  return RockPattern(vec3(0.0), 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
}

RockPattern rock_pattern_add(RockPattern sum, RockPattern sample, float weight) {
  sum.facet_tilt += sample.facet_tilt * weight;
  sum.facet_tone += sample.facet_tone * weight;
  sum.fracture += sample.fracture * weight;
  sum.chipping += sample.chipping * weight;
  sum.detail += sample.detail * weight;
  sum.grain += sample.grain * weight;
  sum.bedding += sample.bedding * weight;
  sum.streak += sample.streak * weight;
  sum.scrub += sample.scrub * weight;
  return sum;
}

float rock_warp(RockProjection projection, float scale, vec2 offset) {
  vec2 q = projection.coord * scale + offset;
  return HAS_MICRODETAIL
             ? micro_sample_grad(q, projection.ddx * scale, projection.ddy * scale).g
             : gradient_fbm_with_footprint(q, rock_footprint_size(projection) * scale);
}

RockPattern sample_rock_pattern(RockProjection projection, vec2 height_derivatives) {
  vec2 coord = projection.coord;
  vec2 rock_ddx = projection.ddx;
  vec2 rock_ddy = projection.ddy;
  float rock_footprint = rock_footprint_size(projection);
  RockPattern pattern = rock_pattern_zero();

  vec2 broken = coord + vec2(rock_warp(projection, 0.23, vec2(5.0, 61.0)),
                             rock_warp(projection, 0.23, vec2(-47.0, 13.0))) *
                            k_soi_facet_wander;
  RockFacet block = rock_facet(broken * projection.facet_frequency);
  float facet_fade = band_limit(
      rock_footprint, max(projection.facet_frequency.x, projection.facet_frequency.y));
  vec2 tilt = block.tilt * facet_fade;
  pattern.facet_tone = mix(0.5, block.tone, facet_fade);
  pattern.fracture = block.seam * facet_fade;

  vec2 detail_coord = coord * 0.62 + vec2(3.3, -11.0);
  pattern.detail =
      (HAS_MICRODETAIL)
          ? micro_sample_grad(detail_coord, rock_ddx * 0.62, rock_ddy * 0.62).g
          : gradient_fbm_with_footprint(detail_coord, rock_footprint * 0.62);
  pattern.scrub = 0.5;
#if SOI_SURFACE_DETAIL
  float chip_fade = band_limit(rock_footprint, 1.3);
  if (chip_fade > k_soi_band_epsilon) {
    RockFacet chip =
        rock_facet(broken * projection.facet_frequency * 3.1 + block.tilt * 9.0);
    tilt += chip.tilt * 0.55 * chip_fade;
    pattern.facet_tone += (chip.tone - 0.5) * 0.35 * chip_fade;
    pattern.chipping = chip.seam * chip_fade;
  }
  float grain_band = band_limit(rock_footprint, 2.4);
  if (HAS_MICRODETAIL) {
    pattern.grain = micro_sample_grad(
                        coord * 2.4 + vec2(-17.0, 8.0), rock_ddx * 2.4, rock_ddy * 2.4)
                        .r *
                    grain_band;
  } else if (grain_band > k_soi_band_epsilon) {
    pattern.grain = gradient_noise(coord * 2.4 + vec2(-17.0, 8.0)) * grain_band;
  }

  float strata_warp = rock_warp(projection, 0.07, vec2(-41.0, 7.0));
  vec2 dip = vec2(0.11, -0.07);
  float strata_height = v_world_pos.y + strata_warp * 2.6 + dot(coord, dip);
  vec2 bed = vec2(coord.x * 0.05, strata_height * 0.55);
  mat2 slope = mat2(projection.across * 1.7, projection.down * 0.10);
  vec2 streak = coord * slope + vec2(17.0, -53.0);
  if (HAS_MICRODETAIL) {
    vec2 bed_dx =
        vec2(rock_ddx.x * 0.05, (height_derivatives.x + dot(rock_ddx, dip)) * 0.55);
    vec2 bed_dy =
        vec2(rock_ddy.x * 0.05, (height_derivatives.y + dot(rock_ddy, dip)) * 0.55);
    pattern.bedding = micro_sample_grad(bed, bed_dx, bed_dy).r;
    pattern.streak = micro_sample_grad(streak, rock_ddx * slope, rock_ddy * slope).g;
  } else {
    pattern.bedding = gradient_noise(bed) *
                      band_limit(max(rock_footprint, length(height_derivatives)), 0.55);
    pattern.streak = gradient_fbm_with_footprint(streak, rock_footprint * 1.7);
  }

  vec2 scrub_coord = coord * 1.15 + vec2(-52.0, 17.0);
  pattern.scrub =
      ((HAS_MICRODETAIL)
           ? micro_sample_grad(scrub_coord, rock_ddx * 1.15, rock_ddy * 1.15).g
           : gradient_fbm_with_footprint(scrub_coord, rock_footprint * 1.15)) *
          0.5 +
      0.5;
#endif
  pattern.facet_tilt = projection.axis_u * tilt.x + projection.axis_v * tilt.y;
  return pattern;
}

struct StrataLook {
  vec3 tone;
  float ledge;
};

// Beds of rock crossing a steep face. They dip, thicken and thin, and only
// surface in places: evenly ruled beds read as a stack of plates.
StrataLook rock_strata(vec2 world_coord, float weight, float mountain) {
  const vec3 k_warm_layer = vec3(1.10, 1.01, 0.88);
  const vec3 k_cool_layer = vec3(0.90, 0.96, 1.04);
  float wander = ecology_noise(world_coord * 0.07 + vec2(31.0, -12.0)) * 1.6 +
                 ecology_noise(world_coord * 0.31 + vec2(-9.0, 44.0)) * 0.40;
  float dip = dot(world_coord, vec2(0.052, -0.037)) * mountain;
  float outcrop = smoothstep(
      -0.16,
      0.24,
      ecology_noise(world_coord * 0.055 + vec2(-73.0, v_world_pos.y * 0.09)));
  weight *= mix(1.0, 0.25 + 0.75 * outcrop, mountain);

  float level = v_world_pos.y * k_soi_strata_frequency + wander + dip;
  StrataLook look = StrataLook(vec3(1.0), 0.0);
  for (int fold = 0; fold < 2; ++fold) {
    bool broad = fold == 0;
    float bed = broad ? level : level * 3.3 + wander * 0.6 + 3.7;
    bed += 0.42 * sin(bed * 1.9);
    float layer = floor(bed);
    float within = fract(bed);
    float layer_tone = fract(sin(layer * 12.9898 + 4.1) * 43758.5453);
    float layer_hue = fract(sin(layer * 78.233 + 1.7) * 43758.5453);
    float fade = weight * (broad ? 1.0 : 0.20) *
                 (1.0 - smoothstep(0.22, 0.75, max(fwidth(bed), 1e-5)));
    look.tone *= mix(vec3(1.0),
                     mix(k_cool_layer, k_warm_layer, layer_hue) *
                         (1.0 + (layer_tone - 0.5) * k_soi_strata_contrast),
                     fade);
    if (broad) {
      float hard = smoothstep(0.30, 0.70, layer_tone) * fade;
      float lip =
          smoothstep(0.82, 0.93, within) * (1.0 - smoothstep(0.93, 1.0, within));
      float undercut = 1.0 - smoothstep(0.0, 0.16, within);
      look.tone *= 1.0 + lip * k_soi_strata_lip * hard;
      look.tone *= 1.0 - undercut * k_soi_strata_undercut * hard;
      look.ledge =
          smoothstep(0.45, 0.92, within) * hard * outcrop * mix(0.85, 0.35, mountain);
    }
  }
  return look;
}

#if SOI_SURFACE_DETAIL
// Bend the projections together in world space so the same cracks and drifts
// do not line up across the map. Include the bend in the mip gradients.
SoiPlace ground_place(vec3 position) {
  vec3 bend = sin(position.zxy * 0.39 + position.yzx * 0.23);
  return soi_place(position + 0.72 * bend);
}

// A painted surface spread over open country: once at the size of a step, and once
// larger and turned, so that its repeat does not show from above.
vec4 painted_ground(SoiPlace at, vec3 axis_u, vec3 axis_v, int layer, float tile) {
  const mat2 k_turn = mat2(0.788, 0.616, -0.616, 0.788);
  const float k_larger = 0.24;
  vec2 coord = vec2(dot(at.position, axis_u), dot(at.position, axis_v)) / tile;
  vec2 dx = vec2(dot(at.dx, axis_u), dot(at.dx, axis_v)) / tile;
  vec2 dy = vec2(dot(at.dy, axis_u), dot(at.dy, axis_v)) / tile;
  vec4 step_wide = soi_surface_texel(vec3(coord, layer), dx, dy);
  // From far off it is tufts and hollows that differ, never blades as long as a man.
  const float k_coarsest = 14.0 / 1024.0;
  float coarser =
      k_larger *
      max(1.0, k_coarsest / (k_larger * max(max(length(dx), length(dy)), 1e-6)));
  vec4 field_wide = soi_surface_texel(vec3(k_turn * coord * k_larger, layer),
                                      k_turn * dx * coarser,
                                      k_turn * dy * coarser);
  vec2 slope = (step_wide.gb * 2.0 - 1.0) * 0.74 +
               (transpose(k_turn) * (field_wide.gb * 2.0 - 1.0)) * 0.55;
  return vec4(slope,
              (step_wide.r - 0.5) * 1.3 + (field_wide.r - 0.5) * 1.5,
              step_wide.a * 0.62 + field_wide.a * 0.38);
}

struct GroundPaint {
  vec3 lean; // of the relief, to take off the normal
  float tone;
  float cavity;
};

// Turf, trodden earth and bare rock, each where the ground is made of it. Earth shows
// between the blades first and rock breaks through where it stands highest.
GroundPaint ground_paint(SoiPlace at,
                         vec4 clumps,
                         vec3 faces,
                         float earthy,
                         float rocky,
                         float snow,
                         float calm) {
  const vec3 k_x = vec3(1.0, 0.0, 0.0);
  const vec3 k_y = vec3(0.0, 1.0, 0.0);
  const vec3 k_z = vec3(0.0, 0.0, 1.0);
  GroundPaint paint = GroundPaint(vec3(0.0), 0.0, 1.0);
  vec4 turf = vec4(0.0, 0.0, 0.0, 0.30);
  vec4 earth = vec4(0.0, 0.0, 0.0, 0.46);
  if (rocky < 0.98 && snow < 0.98) {
    if (earthy < 0.98) {
      vec4 blades = soi_surface_texel(
          vec3(at.position.xz / 2.6, k_surface_turf), at.dx.xz / 2.6, at.dy.xz / 2.6);
      turf = vec4((blades.gb * 2.0 - 1.0) * 0.48 + clumps.xy * 1.05,
                  (blades.r - 0.5) * 0.70 + clumps.z,
                  blades.a * 0.45 + clumps.w * 0.55);
    }
    if (earthy > 0.02) {
      earth = painted_ground(at, k_x, k_z, k_surface_earth, 3.1);
    }
  }
  float bare = smoothstep(0.30, 0.70, earthy + (0.24 - turf.w) * 0.9);
  vec4 loose =
      mix(turf * vec4(0.62, 0.62, 1.0, 1.0), earth * vec4(0.80, 0.80, 1.0, 1.0), bare);
  float sunk =
      mix(smoothstep(0.04, 0.42, turf.w), smoothstep(0.00, 0.46, earth.w), bare);
  paint.lean = vec3(loose.x, 0.0, loose.y);
  paint.tone = loose.z;
  paint.cavity = mix(0.72, 1.06, sunk);
  if (rocky > 0.02 && snow < 1.0) {
    vec4 stone = vec4(0.0);
    vec3 lean = vec3(0.0);
    if (faces.y > 0.0) {
      vec4 side = painted_ground(at, k_x, k_z, k_surface_rock, 4.2);
      stone += side * faces.y;
      lean += vec3(side.x, 0.0, side.y) * faces.y;
    }
    if (faces.x > 0.0) {
      vec4 side = painted_ground(at, k_z, k_y, k_surface_rock, 4.2);
      stone += side * faces.x;
      lean += vec3(0.0, side.y, side.x) * faces.x;
    }
    if (faces.z > 0.0) {
      vec4 side = painted_ground(at, k_x, k_y, k_surface_rock, 4.2);
      stone += side * faces.z;
      lean += vec3(side.x, side.y, 0.0) * faces.z;
    }
    float bared = smoothstep(0.30, 0.70, rocky + (stone.w - 0.66) * 0.6);
    paint.lean = mix(paint.lean, lean, bared);
    paint.tone = mix(paint.tone, stone.z, bared);
    paint.cavity =
        mix(paint.cavity, mix(0.66, 1.05, smoothstep(0.20, 0.66, stone.w)), bared);
  }
  if (snow > 0.02) {
    // Snow covers the rock faces as well as the meadow beneath it.
    vec4 drift = painted_ground(at, k_x, k_z, k_surface_sand, 3.4);
    paint.lean = mix(paint.lean, vec3(drift.x, 0.0, drift.y) * 0.45, snow);
    paint.tone = mix(paint.tone, drift.z * 0.35, snow);
    paint.cavity = mix(paint.cavity, 1.0, snow);
  }
  paint.lean *= calm;
  paint.tone *= calm;
  paint.cavity = mix(1.0, paint.cavity, calm);
  return paint;
}
#endif

const vec3 k_blight_vein_color = vec3(0.125, 0.78, 0.685);
const float k_blight_vein_day = 0.36;

vec3 blighted_ground(vec3 ground, float blight, float fissure) {
  float value = dot(ground, k_sward_luma);
  vec3 ash = mix(vec3(0.058, 0.085, 0.109),
                 vec3(0.205, 0.272, 0.285),
                 clamp(value * 1.4, 0.0, 1.0));
  ash = mix(ash, vec3(0.029, 0.046, 0.058), fissure * 0.70);
  float fringe = clamp(blight * (1.0 - blight) * 3.8, 0.0, 1.0);
  vec3 dust = mix(vec3(value * 0.84), vec3(0.245, 0.297, 0.306), 0.54);
  return mix(mix(ground, dust, fringe * 0.68), ash, smoothstep(0.06, 0.82, blight));
}

vec3 blight_glow(float vein) {
  return k_blight_vein_color * vein *
         mix(k_blight_vein_day, 1.0, environment_darkness_amount());
}

// What grows on a field: its colour, the slope of its furrows and plants, and the shade
// between them.
struct FarmCover {
  vec3 color;
  vec2 gradient;
  float occlusion;
};

FarmCover farm_cover(vec3 ground, vec2 farm_pos, float farm_px, float tilled_ground) {
  FarmCover farm = FarmCover(ground, vec2(0.0), 1.0);
  FarmPlot plot = soi_farm_plot(farm_pos);
  float tilled = smoothstep(0.45, 0.60, tilled_ground);
  float body = soi_farm_body(plot, farm_px) * tilled;
  float track = (1.0 - smoothstep(k_farm_track_half_width - 0.25,
                                  k_farm_track_half_width + 0.25 + farm_px,
                                  plot.track)) *
                tilled;
  vec2 across_rows = vec2(-plot.along.y, plot.along.x);
  float mottle = noise21(farm_pos * 0.85);
  float broad = noise21(farm_pos * 0.09 + vec2(4.0, 9.0));
  vec3 loam = mix(u_soil_color, vec3(0.34, 0.25, 0.17), 0.55);
  vec3 crop_color = ground;
  if (plot.kind == k_farm_wheat || plot.kind == k_farm_green_corn) {
    // Standing corn: drill rows close together, and the wind walking over it.
    float period = 0.42;
    float resolve = 1.0 - smoothstep(0.30, 0.85, farm_px / period);
    float wave = cos(6.2832 * plot.row / period);
    vec3 corn = soi_farm_corn(plot);
    corn *= 1.0 + 0.085 * wave * resolve;
    corn *= 0.90 + 0.16 * mottle + 0.10 * (broad - 0.5);
    float gust = sin(dot(farm_pos, vec2(0.21, 0.13)) - environment_cloud_time() * 1.25 +
                     broad * 7.0);
    float lull =
        sin(dot(farm_pos, vec2(-0.047, 0.083)) + environment_cloud_time() * 0.31);
    corn *= 1.0 + 0.075 * gust * (0.55 + 0.45 * lull);
    crop_color = corn;
    farm.gradient = across_rows * (-sin(6.2832 * plot.row / period)) * 0.55 * resolve;
    farm.occlusion = 1.0 - 0.10 * (0.5 - 0.5 * wave) * resolve;
  } else if (plot.kind == k_farm_ploughed) {
    float period = 0.92;
    float resolve = 1.0 - smoothstep(0.30, 0.85, farm_px / period);
    float wave = cos(6.2832 * plot.row / period);
    float ridge = 0.5 + 0.5 * wave;
    // Dry clods, paler than wet earth: men have to stand out on them.
    vec3 turned = mix(loam, vec3(0.60, 0.48, 0.32), 0.52) * mix(0.94, 1.08, plot.tone);
    vec3 furrow = mix(turned * 0.88, turned * 1.04, mix(0.5, ridge, resolve));
    furrow *= 0.92 + 0.16 * mottle;
    // Stubble left from the last harvest on the paler plots: broken lines of straw
    // along the ridges, which run together into one tone from afar.
    vec2 on_ridge =
        vec2(dot(farm_pos, plot.along) * 0.7, floor(plot.row / period + 0.5) * 3.7);
    float straw = ridge * smoothstep(0.30, 0.75, noise21(on_ridge));
    float stubble = step(0.55, plot.grain) * mix(0.25, straw, resolve);
    crop_color = mix(furrow, vec3(0.66, 0.55, 0.30), stubble * 0.50);
    farm.gradient = across_rows * (-sin(6.2832 * plot.row / period)) * 0.60 * resolve;
    farm.occlusion = 1.0 - 0.08 * (1.0 - ridge) * resolve;
  } else if (plot.kind == k_farm_vines || plot.kind == k_farm_garden) {
    bool vines = plot.kind == k_farm_vines;
    float period = vines ? 2.5 : 1.05;
    float resolve = 1.0 - smoothstep(0.30, 0.85, farm_px / period);
    FarmPlant plant = soi_farm_plant(plot, farm_pos);
    float off_row = plant.offset.y;
    float plant_seed = plant.seed;
    float reach = plant.reach;
    vec2 offset = plant.offset;
    float away = length(offset);
    float leaf = 1.0 - smoothstep(reach - 0.14, reach + 0.04 + farm_px, away);
    // Seen from too far to count the plants, a row is a soft green band.
    float band = 1.0 - smoothstep(reach * 0.55, reach * 1.25, abs(off_row));
    leaf = mix(band * 0.80, leaf, resolve);
    vec3 bed = loam * (vines ? mix(1.25, 1.55, plot.tone) : mix(0.78, 1.00, plot.tone));
    bed *= 0.90 + 0.20 * mottle;
    vec3 foliage =
        vines ? mix(vec3(0.17, 0.31, 0.10), vec3(0.30, 0.44, 0.14), plant_seed)
              : mix(mix(vec3(0.24, 0.45, 0.24), vec3(0.42, 0.58, 0.18), plot.grain),
                    vec3(0.30, 0.50, 0.30),
                    plant_seed * 0.5);
    float dome = leaf * clamp(1.0 - away / max(reach, 1e-3), 0.0, 1.0);
    foliage *= 0.82 + 0.36 * dome;
    crop_color = mix(bed, foliage, leaf);
    vec2 outward = (plot.along * offset.x + across_rows * offset.y) / max(reach, 1e-3);
    farm.gradient = -outward * leaf * (vines ? 2.2 : 1.4) * resolve;
    // The plant shades the bed on the side away from the sun.
    vec2 sun_ground = environment_primary_direction().xz;
    vec2 shade_at =
        offset + vec2(dot(sun_ground, plot.along), dot(sun_ground, across_rows)) *
                     (vines ? 0.55 : 0.22);
    float shade = (1.0 - smoothstep(reach - 0.10, reach + 0.16, length(shade_at))) *
                  (1.0 - leaf) * resolve;
    farm.occlusion = 1.0 - 0.34 * shade;
  } else {
    // Pasture: left to the sward, grazed short and a little lusher.
    crop_color = ground * vec3(0.94, 1.04, 0.90);
  }
  vec3 rut = mix(u_soil_color, vec3(0.65, 0.455, 0.275), 0.62) * (0.92 + 0.14 * mottle);
  float wheel = 1.0 - smoothstep(0.10, 0.24, abs(abs(plot.track - 0.1) - 0.55));
  rut *= 1.0 - 0.14 * wheel * (1.0 - smoothstep(0.30, 0.85, farm_px / 0.5));
  // Baulks between plots keep the wild sward, a shade darker for its length.
  ground = mix(ground, ground * vec3(0.88, 0.95, 0.84), tilled * 0.6);
  ground = mix(ground, crop_color, body);
  ground = mix(ground, rut, track * 0.85);
  farm.gradient *= body;
  farm.occlusion = mix(1.0, farm.occlusion, body);
  farm.color = ground;
  return farm;
}

// These fields are baked once per map.
vec3 baked_ground(out vec3 normal, out float cavity, out vec4 detail_field) {
  normal = normalize(v_normal);
  cavity = 1.0;
  if (u_has_field_tex == 1) {
    vec2 height_uv = v_world_pos.xz * u_height_uv_scale + u_height_uv_offset;
    vec4 fields = texture(u_field_tex, height_uv);
    normal = normalize(mix(normal, normalize(vec3(fields.z, 1.0, fields.w)), 0.55));
    cavity = mix(0.70, 1.0, smoothstep(0.30, 0.92, fields.x));
  }

  vec4 macro_field = vec4(0.5);
  detail_field = vec4(0.5);
  if (HAS_NOISE_ATLAS) {
    vec2 atlas_uv = v_world_pos.xz / max(u_noise_atlas_world_size, vec2(1e-4)) + 0.5;
    macro_field = texture(u_noise_atlas, atlas_uv);
    detail_field = texture(u_noise_atlas_detail, atlas_uv);
  }

  float slope = 1.0 - clamp(normal.y, 0.0, 1.0);
  float rock_threshold = clamp(u_slope_rock_threshold, 0.08, 0.88);

  vec3 ground = mix(u_grass_primary, u_grass_secondary, macro_field.r);
  ground = mix(ground, u_grass_dry, smoothstep(0.46, 0.90, macro_field.a) * 0.62);
  ground = biome_grass_color(ground, u_ground_type, macro_field.a, 1.0);
  ground = mix(ground,
               biome_earth(mix(u_soil_color, u_grass_dry, 0.35), macro_field.g),
               broken_edge(smoothstep(0.60, 0.96, macro_field.g) * 0.70, 0.0) * 0.62);
  // A slope too steep to hold the snow is bare rock and never meadow.
  float snowbound = clamp(u_snow_coverage, 0.0, 1.0);
  ground = mix(ground,
               biome_slate(mix(u_rock_low, u_rock_high, detail_field.g)),
               max(smoothstep(rock_threshold, rock_threshold + 0.20, slope),
                   snowbound * smoothstep(0.04, 0.14, slope)));
  ground = mix(ground, u_snow_color, snowbound * smoothstep(0.42, 0.86, normal.y));

  vec3 hue_shift = mix(k_soi_terrain_hue_cool,
                       k_soi_terrain_hue_warm,
                       smoothstep(0.35, 0.65, detail_field.b));
  ground *= mix(vec3(1.0), hue_shift, k_soi_terrain_hue_amount * (1.0 - snowbound));
  float worn_ground = smoothstep(0.16, 0.52, detail_field.a) * (1.0 - slope * 1.5) *
                      (1.0 - u_snow_coverage);
  vec3 worn_color =
      biome_earth(mix(u_grass_dry, u_soil_color, 0.42), detail_field.b) * 0.92;
  worn_ground = broken_edge(worn_ground, 0.0);
  ground = mix(ground, worn_color, worn_ground * k_soi_terrain_earth_amount);
  ground *= 0.94 + 0.12 * detail_field.r;

  ground = biome_surface_saturation(ground, u_grass_saturation, 0.0);
  ground *= u_tint;

  return ground;
}

// The ground from its baked maps alone: all of it on Low, and elsewhere the land nobody
// has scouted, whose grey would swallow the finer painting.
vec3 plain_ground() {
#if SOI_QUALITY_TIER > SOI_TIER_LOW
  float pixel = max(length(fwidth(v_world_pos.xz)), 1e-4);
#endif
  vec3 normal;
  float cavity;
  vec4 detail;
  vec3 ground = baked_ground(normal, cavity, detail);
  vec2 uv = v_world_pos.xz * u_height_uv_scale + u_height_uv_offset;
  vec4 cover = u_has_cover_tex == 1 ? texture(u_cover_tex, uv) : vec4(0.0);
  float exposed = 1.0 - clamp(u_snow_coverage, 0.0, 1.0) * 0.82;
  float forest = max(cover.r, 0.45 * max(cover.b, 0.0));
  // These mipmapped samples give the ground texture even where the grass
  // budget is small, and keep it stable during long camera pans.
  if (HAS_MICRODETAIL) {
    vec2 patch_noise = micro_sample(v_world_pos.xz * 0.62).rg;
    float grain = micro_sample(v_world_pos.xz * 4.5).r;
    ground = mix(ground,
                 u_soil_color * u_tint,
                 0.18 * smoothstep(0.39, 0.72, patch_noise.x) * exposed);
    ground *= 0.90 + 0.20 * grain + 0.26 * patch_noise.y;
  }
  ground *= 1.0 - 0.33 * forest * exposed;
#if SOI_QUALITY_TIER == SOI_TIER_LOW
  ground *= mix(1.0, 0.81, exposed);
#endif
#if SOI_SURFACE_DETAIL
  SoiPlace place = ground_place(v_world_pos);
  float turf = painted_ground(
                   place, vec3(1.0, 0.0, 0.0), vec3(0.0, 0.0, 1.0), k_surface_turf, 2.6)
                   .z;
  ground *= 1.0 + 0.55 * turf * exposed;
#endif
  ground =
      mix(ground, biome_slate(u_rock_low), clamp(cover.a, 0.0, 1.0) * 0.42 * exposed);

#if SOI_QUALITY_TIER == SOI_TIER_LOW
  if (cover.b < 0.0) {
    FarmPlot plot = soi_farm_plot(v_world_pos.xz);
    vec3 crop = plot.kind == k_farm_ploughed  ? mix(u_soil_color, u_grass_dry, 0.35)
                : plot.kind == k_farm_pasture ? ground
                                              : soi_farm_corn(plot);
    ground =
        mix(ground,
            crop,
            soi_farm_body(plot, 0.25) * smoothstep(0.45, 0.60, -cover.b) * exposed);
  }
#else
  float shade = 1.0;
  if (cover.b < -0.01) {
    FarmCover farm = farm_cover(ground, v_world_pos.xz, pixel, -cover.b);
    ground = mix(ground, farm.color, exposed);
    normal = normalize(normal - vec3(farm.gradient.x, 0.0, farm.gradient.y) *
                                    (0.5 * k_soi_farm_relief * exposed));
    shade = farm.occlusion;
  }
#endif

  float road = clamp(cover.g, 0.0, 1.0);
  float town = clamp(cover.g - 2.0, 0.0, 1.0);
  vec3 paving = mix(k_soi_town_earth, soi_quarried(k_soi_paving_stone), town);
#if SOI_QUALITY_TIER == SOI_TIER_LOW
  float worn_by_wheels = road * 0.88;
#else
  float shoulder = smoothstep(0.35, 0.80, road + (detail.g - 0.5) * 0.4);
  float worn_by_wheels = mix(shoulder * k_soi_road_verge_amount, road * 0.88, town);
  paving = mix(mix(u_soil_color, u_grass_dry, 0.42), paving, town);
#endif
  ground = mix(ground, paving, worn_by_wheels * exposed);
  ground *= (0.87 + 0.26 * detail.g) * (1.0 - 0.22 * max(cover.a - 1.0, 0.0));

  float blight = sample_shrine_corruption(v_world_pos.xz);
  float fissure = 1.0 - smoothstep(0.005, 0.04, abs(detail.b - 0.5));
  ground = blighted_ground(ground, blight, fissure);
  vec3 light = soi_surface_lighting_scaled(normal, 0.80) * (u_ambient_boost * cavity);
  vec3 lit = ground * light;
#if SOI_QUALITY_TIER > SOI_TIER_LOW
  lit = mix(lit * shade,
            lit * environment_shadow_tint(),
            directional_shadow_amount(v_world_pos, normal, k_shadow_plain));
  lit *= ground_daylight_gain(ground_open_light());
#endif
  lit += ground * local_lighting(v_world_pos, normal);
  if (blight > 0.3) {
    float glow = 0.78 + 0.22 * sin(environment_cloud_time() * 1.3 + detail.r * 9.0);
    lit += blight_glow(fissure * glow * smoothstep(0.3, 0.9, blight));
  }
  if (u_horizon_dressing > 0.5) {
    float fade = smoothstep(25.0, 170.0, length(u_camera_pos - v_world_pos));
    lit = mix(lit,
              environment_horizon_haze() * environment_exposure(),
              (1.0 - v_feature_foot) * (0.18 + 0.48 * fade));
  }
  return lit;
}

// The floor of the Colosseum: an oval of raked sand within the podium wall, and a strip
// of the same sand through each of the four gates.
const vec2 k_arena_radii = vec2(21.0, 16.0);
const float k_arena_gate_half_width = 3.1;
const float k_rake_pitch = 0.235;
const float k_rake_width = 7.0 * k_rake_pitch;

// The same opening interrupts the sand's edge and the shade under the wall.
float arena_gate_amount(vec2 p) {
  float strip = min(abs(p.x), abs(p.y));
  return 1.0 - smoothstep(k_arena_gate_half_width - 0.5,
                          k_arena_gate_half_width + 0.5,
                          strip);
}

float arena_floor_amount(vec2 p) {
  float within = length(p / k_arena_radii);
  return max(1.0 - smoothstep(1.10, 1.16, within), arena_gate_amount(p));
}

float arena_wall_foot(vec2 p) {
  float within = length(p / k_arena_radii);
  float foot = smoothstep(0.90, 0.995, within) * (1.0 - smoothstep(1.0, 1.05, within));
  return foot * (1.0 - arena_gate_amount(p));
}

// Slaves draw the rake along the wall, ring inside ring, and each turn leaves a low
// ridge beside the last. That lasts until the first fight: only near the wall are the
// lines still whole, the middle is trodden soft.
vec3 arena_sand() {
  vec2 p = v_world_pos.xz;
  vec2 broad = micro_sample(p * 0.17 + vec2(5.0, -9.0)).rg;
  float churned = micro_sample(p * 0.62 + vec2(-3.0, 14.0)).g;
  float grain = micro_sample(p * 9.0).r;

  vec2 scaled = p / k_arena_radii;
  float within = length(scaled);
  // Metres from the middle along the short axis. No hand keeps a perfect ring.
  float ring = within * k_arena_radii.y + 0.34 * broad.y + 0.07 * churned;
  float pixel = max(fwidth(ring), 1e-4);
  vec2 outward = normalize(scaled / k_arena_radii + vec2(1e-6));

  // Foot traffic fans out from each passage and merges into the churned centre.
  float across = min(abs(p.x), abs(p.y)) + 0.55 * broad.y + 0.28 * churned;
  float path = smoothstep(0.38, 0.88, within) *
               (1.0 - smoothstep(0.55, k_arena_gate_half_width, across));
  float trodden = smoothstep(0.45,
                             1.05,
                             1.30 * (1.0 - smoothstep(0.34, 0.96, within)) +
                                 0.85 * churned + 0.35 * broad.y);
  trodden = mix(trodden, 1.0, max(path, smoothstep(0.97, 1.06, within)));

  float lines = 1.0 - smoothstep(0.22, 0.62, pixel / k_rake_pitch);
  float phase = 6.2831853 * ring / k_rake_pitch;
  // The noise is signed. A light pass should never invert the furrows.
  float pressure = clamp(0.52 + 0.65 * broad.x, 0.08, 1.0);
  float raked = lines * (1.0 - trodden) * pressure;
  float turn = ring / k_rake_width;
  float flank = (fract(turn) - 0.5) * k_rake_width;
  float seams = (1.0 - smoothstep(0.10, 0.40, pixel)) * (1.0 - trodden);
  float ridge = (1.0 - smoothstep(0.03, 0.11 + pixel, abs(flank))) * seams;
  // Round the crest where the rake turns. The two sides catch opposite light.
  float crest = 1.0 - 2.0 * smoothstep(-0.04 - pixel, 0.04 + pixel, flank);
  float swath = 0.5 * cos(3.14159265 * turn) *
                (1.0 - smoothstep(0.25, 0.9, pixel)) * (1.0 - trodden);
  vec2 slope = outward * (0.27 * sin(phase) * raked + 0.24 * crest * ridge);
#if SOI_SURFACE_DETAIL
  // Heels and shields leave soft hollows with a little wall of sand round each.
  SoiPlace place = ground_place(v_world_pos);
  vec4 heaps = painted_ground(
      place, vec3(0.8, 0.0, 0.6), vec3(-0.6, 0.0, 0.8), k_surface_sand, 2.2);
  vec4 steps = painted_ground(
      place, vec3(0.6, 0.0, -0.8), vec3(0.8, 0.0, 0.6), k_surface_earth, 1.7);
  slope += trodden * (0.55 * heaps.xy + 0.42 * steps.xy);
  float relief = trodden * (0.40 * heaps.z + 0.28 * steps.z);
#else
  float relief = trodden * churned * 0.10;
#endif
  // Fine sand packs down in the gate tracks.
  float loose = 1.0 - 0.38 * path;
  slope *= loose;
  vec3 normal = normalize(vec3(-slope.x, 1.0, -slope.y));

  float damp = 0.20 + 0.16 * broad.x + 0.15 * trodden + 0.10 * path +
               0.10 * raked * (0.5 - 0.5 * cos(phase)) - 0.07 * ridge;
  vec3 sand = mix(u_grass_dry, u_soil_color, clamp(damp, 0.0, 1.0)) * u_tint;
  sand *= 1.0 + 0.035 * swath + (relief + 0.10 * grain) * loose;
  // The foot of the wall sees half the sky, and the broom never quite reaches it.
  sand *= 1.0 - 0.30 * arena_wall_foot(p);

  vec3 lit = sand * soi_surface_lighting_scaled(normal, 0.86) * u_ambient_boost;
#if SOI_QUALITY_TIER > SOI_TIER_LOW
  lit = mix(lit,
            lit * environment_shadow_tint(),
            directional_shadow_amount(v_world_pos, vec3(0.0, 1.0, 0.0)));
  lit *= ground_daylight_gain(ground_open_light());
#endif
  return lit + sand * local_lighting(v_world_pos, normal);
}

void main() {
  VisibilityMask visibility = visibility_mask_fetch(v_world_pos.xz);
  if (u_horizon_dressing > 0.5) {

    // Carry the edge tile's fog onto the adjoining foothill, then reveal
    // the purely scenic slopes as the mesh recedes from the battlefield.
    visibility.seen_now = mix(1.0, visibility.seen_now, v_feature_foot);
    visibility.known = mix(1.0, visibility.known, v_feature_foot);
  }
  if (u_ground_type == k_arena_sand && u_horizon_dressing < 0.5) {
    float floor_amount = arena_floor_amount(v_world_pos.xz);
    vec3 floor_color = floor_amount > 0.0 ? arena_sand() : vec3(0.0);
    vec3 street = floor_amount < 1.0 ? plain_ground() : vec3(0.0);
    frag_color = vec4(apply_visibility_world_shading(
                          mix(street, floor_color, floor_amount), visibility),
                      1.0);
    return;
  }

#if SOI_QUALITY_TIER == SOI_TIER_LOW
  vec3 lit_color = apply_visibility_world_shading(plain_ground(), visibility);
#else
  // Only deep inside unscouted land may a fragment stop here: one that stops takes the
  // derivatives of its neighbours with it, so none of them may show the full painting.
  float scouting_step = fwidth(visibility.known);
  float scouted = visibility_unseen_blend(visibility);
  vec3 unscouted_color = vec3(0.0);
  if (scouted < 1.0) {
    unscouted_color = unseen_surface_color(plain_ground());
    if (visibility.known + 2.0 * scouting_step <= k_visibility_unseen_cutoff) {
      frag_color = vec4(unscouted_color, 1.0);
      return;
    }
  }

  vec3 facet_normal = geom_normal();
  float tile_scale = max(u_tile_size, 0.0001);
  vec2 world_coord = (v_world_pos.xz / tile_scale) + u_noise_offset;

  vec2 world_dx = dFdx(world_coord);
  vec2 world_dy = dFdy(world_coord);
  float coord_footprint = max(length(abs(world_dx) + abs(world_dy)), 1e-5);
  vec2 height_derivatives = vec2(dFdx(v_world_pos.y), dFdy(v_world_pos.y));

  vec2 side_x_coord =
      vec2(v_world_pos.z, v_world_pos.y) / tile_scale + u_noise_offset.yx;
  vec2 side_z_coord = vec2(v_world_pos.x, v_world_pos.y) / tile_scale + u_noise_offset;

  RockProjection side_x_projection =
      upright_rock_projection(side_x_coord, vec3(0.0, 0.0, 1.0));
  RockProjection side_z_projection =
      upright_rock_projection(side_z_coord, vec3(1.0, 0.0, 0.0));
#if SOI_SURFACE_DETAIL
  SoiPlace place = ground_place(v_world_pos);
#endif
  vec4 clumps = k_soi_level_sward;
#if SOI_SURFACE_DETAIL
  clumps = meadow_clumps(place, 0.5 + 0.9 * micro_sample(v_world_pos.xz * 0.11).g);
  // From where a battle is commanded, a clump is as large as a soldier and a stand of
  // them as large as a company. They must stay far weaker than both.
  float from_afar = ground_tactical_distance(length(u_camera_pos - v_world_pos));
  clumps.xy *= mix(0.50, 0.16, from_afar);
  clumps.z *= mix(0.45, 0.14, from_afar);
  clumps.w = mix(clumps.w, k_soi_clump_mean, mix(0.35, 0.72, from_afar));
#endif

  vec3 to_camera = u_camera_pos - v_world_pos;
  float view_distance = max(length(to_camera), 1e-4);
  vec3 view_dir = to_camera / view_distance;
  float tactical = ground_tactical_distance(view_distance);
  float biome_forest = float(u_ground_type == k_forest_mud);
  float biome_dry = float(u_ground_type == k_grass_dry);
  float biome_rocky = float(u_ground_type == k_soil_rocky);
  float biome_alpine = float(u_ground_type == k_alpine_mix);
  float biome_fertile = float(u_ground_type == k_soil_fertile);
  float mountain_surface = clamp(v_landform.y, 0.0, 1.0);
  float hill_surface = clamp(v_landform.x, 0.0, 1.0 - mountain_surface);

  float entry_mask = clamp(v_entry_mask, 0.0, 1.0);
  float feature_foot = clamp(v_feature_foot, 0.0, 1.0);

  feature_foot *= 1.0 - step(0.5, u_horizon_dressing);
  float feature_interior = 1.0 - smoothstep(0.18, 0.88, feature_foot);

  vec3 smooth_normal = normalize(v_normal);
  float facet_break = 1.0 - clamp(dot(facet_normal, smooth_normal), 0.0, 1.0);
  float facet_weight = 0.20 * smoothstep(0.30, 0.80, facet_break);
  vec3 normal = normalize(mix(smooth_normal, facet_normal, facet_weight));

  vec2 height_uv = v_world_pos.xz * u_height_uv_scale + u_height_uv_offset;

  vec4 baked_fields =
      (u_has_field_tex == 1) ? texture(u_field_tex, height_uv) : vec4(0.0);
  vec4 ground_ecology =
      (u_has_cover_tex == 1) ? texture(u_cover_tex, height_uv) : vec4(0.0);
  float road_verge = min(ground_ecology.g, 1.0);
  float yard_ground = clamp(ground_ecology.g - 1.0, 0.0, 1.0);
  float town_ground = clamp(ground_ecology.g - 2.0, 0.0, 1.0);
  float tilled_ground = max(-ground_ecology.b, 0.0);
  float talus_apron = min(ground_ecology.a, 1.0);
  float wall_foot = clamp(ground_ecology.a - 1.0, 0.0, 1.0);

  if (u_has_height_tex == 1) {
    vec3 hm_n = (u_has_field_tex == 1)
                    ? normalize(vec3(baked_fields.z, 1.0, baked_fields.w))
                    : heightmap_normal(height_uv);
    float slope0 = 1.0 - clamp(normal.y, 0.0, 1.0);

    float w = 0.18 * (1.0 - 0.24 * smoothstep(0.78, 0.98, slope0));
    w *= (1.0 - 0.38 * entry_mask - 0.12 * feature_foot);
    normal = normalize(mix(normal, hm_n, w));
  }

  float slope = 1.0 - clamp(normal.y, 0.0, 1.0);
  slope *= (1.0 - 0.25 * entry_mask);
  slope *= (1.0 - 0.10 * feature_foot);
  float entry_shelter = entry_mask * (1.0 - smoothstep(0.18, 0.55, slope));
  float entry_core = smoothstep(0.42, 0.82, entry_mask);
  float foot_shelter = feature_foot * (1.0 - smoothstep(0.34, 0.74, slope));
  float entry_toe =
      entry_mask * (1.0 - smoothstep(0.24, 0.62, slope * (1.0 - 0.25 * entry_mask)));
  float entry_face = entry_core * smoothstep(0.045, 0.16, slope) *
                     (1.0 - smoothstep(0.58, 0.82, slope));
  float entry_signal = entry_core * (0.30 + 0.70 * smoothstep(0.025, 0.14, slope));
  float curvature =
      (u_has_field_tex == 1)
          ? baked_fields.y
          : ((u_has_height_tex == 1) ? compute_curvature()
                                     : curvature_from_normal_field(smooth_normal) *
                                           k_soi_normal_field_curvature_trust);
  float curvature_response = clamp(u_curvature_response, 0.0, 1.0);
  float ridge_response = clamp(u_ridge_response, 0.0, 1.0);
  float gully_response = clamp(u_gully_response, 0.0, 1.0);
  float curvature_gain = mix(1.0, 2.2, curvature_response);
  float ridge_threshold = mix(0.02, 0.008, ridge_response);
  float gully_threshold = mix(0.02, 0.008, gully_response);
  float ridge_mask =
      smoothstep(0.0, ridge_threshold, max(0.0, curvature * curvature_gain));
  float gully_mask =
      smoothstep(0.0, gully_threshold, max(0.0, -curvature * curvature_gain));

  vec2 key_ground = environment_primary_direction().xz;
  float key_ground_length = length(key_ground);
  key_ground =
      (key_ground_length > 1e-4) ? key_ground / key_ground_length : vec2(1.0, 0.0);
  float normal_ground_length = length(normal.xz);
  float slope_aspect = (normal_ground_length > 1e-4)
                           ? dot(normal.xz / normal_ground_length, key_ground)
                           : 0.0;
  float sunward_aspect = smoothstep(-0.18, 0.82, slope_aspect);
  float leeward_aspect = smoothstep(-0.18, 0.82, -slope_aspect);

  float hill_body = hill_surface * mix(0.55, 1.0, feature_interior);
  float hill_shoulder = hill_body * smoothstep(0.025, 0.15, slope) *
                        (1.0 - smoothstep(0.38, 0.66, slope));
  float hill_face = hill_surface * smoothstep(0.16, 0.54, slope);
  float hill_crown = hill_body * (1.0 - smoothstep(0.08, 0.24, slope)) *
                     smoothstep(0.18, 0.78, ridge_mask);
  float hill_hollow = hill_body * gully_mask * (1.0 - smoothstep(0.30, 0.62, slope));
  float mountain_crag = mountain_surface * smoothstep(0.055, 0.30, slope);
  float mountain_crest =
      mountain_surface * ridge_mask * (1.0 - smoothstep(0.45, 0.78, slope));

  float sky_openness =
      (u_has_field_tex == 1)
          ? baked_fields.x
          : ((u_has_height_tex == 1)
                 ? terrain_sky_openness(height_uv, sample_height(height_uv))
                 : 1.0 - clamp(-curvature * curvature_gain * 6.0, 0.0, 0.55));

  float sheltered_ground = smoothstep(0.35, 0.92, sky_openness);
  float terrain_cavity = 1.0 - sheltered_ground;

  float macro_scale = max(u_macro_noise_scale, 0.010);
  float detail_scale = max(u_detail_noise_scale, 0.045);
  vec2 domain_warp = (HAS_MICRODETAIL)
                         ? vec2(micro_sample(world_coord * macro_scale * 0.43 + 13.7).g,
                                micro_sample(world_coord * macro_scale * 0.43 - 9.2).g)
                         : vec2(gradient_fbm(world_coord * macro_scale * 0.43 + 13.7),
                                gradient_fbm(world_coord * macro_scale * 0.43 - 9.2));

  vec4 baked_noise = vec4(0.0);
  vec4 baked_noise_detail = vec4(0.0);
  if (HAS_NOISE_ATLAS) {
    vec2 atlas_uv = v_world_pos.xz / max(u_noise_atlas_world_size, vec2(1e-4)) + 0.5;
    baked_noise = texture(u_noise_atlas, atlas_uv);
    baked_noise_detail = texture(u_noise_atlas_detail, atlas_uv);
  }

  float regional_field =
      (HAS_NOISE_ATLAS) ? baked_noise.r
                        : clamp(0.5 + gradient_fbm(world_coord * macro_scale * 0.56 +
                                                   domain_warp * 0.85) *
                                          0.72,
                                0.0,
                                1.0);
  float soil_field = (HAS_NOISE_ATLAS)
                         ? baked_noise.g
                         : clamp(0.5 + gradient_fbm(world_coord * macro_scale * 4.80 +
                                                    domain_warp * 0.65 + 31.0) *
                                           0.72,
                                 0.0,
                                 1.0);
  float moisture_field =
      (HAS_NOISE_ATLAS) ? baked_noise.b
                        : clamp(0.5 + gradient_fbm(world_coord * macro_scale * 1.80 -
                                                   domain_warp * 0.60 + 73.0) *
                                          0.68,
                                0.0,
                                1.0);
  float meadow_field =
      (HAS_NOISE_ATLAS)
          ? baked_noise.a
          : clamp(0.5 + gradient_fbm(world_coord * macro_scale * 1.05 +
                                     domain_warp * 0.48 + vec2(-47.0, 26.0)) *
                            0.70,
                  0.0,
                  1.0);
  float thatch_field =
      (HAS_NOISE_ATLAS)
          ? baked_noise_detail.r
          : clamp(0.5 + gradient_fbm(world_coord * macro_scale * 2.60 -
                                     domain_warp * 0.32 + vec2(21.0, -39.0)) *
                            0.66,
                  0.0,
                  1.0);
  vec2 surface_detail_coord = world_coord * detail_scale * 2.8 + vec2(5.7, -2.1);
  float surface_detail = (HAS_MICRODETAIL) ? micro_sample(surface_detail_coord).g
                                           : gradient_fbm(surface_detail_coord);
  float worn_breakup = ecology_noise(world_coord * 0.085 + vec2(-19.0, 53.0));
  float slope_soil_breakup = ecology_noise(world_coord * 0.21 + vec2(-31.0, 7.0));
  float verge_breakup = ecology_noise(world_coord * 0.48 + vec2(7.0, 41.0));
  float verge_drift = ecology_noise(world_coord * 0.12 + vec2(-61.0, -17.0));
  float talus_breakup = ecology_noise(world_coord * 0.36 + vec2(23.0, -47.0));
  float understory_patch = ecology_noise(world_coord * 0.16 + vec2(-5.0, 21.0));
  float forest_edge_noise = ecology_noise(world_coord * 0.065 + vec2(-37.0, 19.0));
  float forest_cover =
      clamp(ground_ecology.r +
                forest_edge_noise * 1.6 * ground_ecology.r * (1.0 - ground_ecology.r),
            0.0,
            1.0);
  float forest_margin = max(ground_ecology.b, 0.0);
  float grain_frequency = detail_scale * 11.0;
  float granular_frequency = detail_scale * 31.0;
  float speck_frequency = detail_scale * 92.0;
  float grain_fade = band_limit(coord_footprint, grain_frequency);
  float granular_fade = band_limit(coord_footprint, granular_frequency);
  float speck_fade = band_limit(coord_footprint, speck_frequency);
  float surface_grain = 0.0;
  float granular = 0.0;
  float speckle = 0.0;
#if SOI_SURFACE_DETAIL
  if (HAS_MICRODETAIL) {
    surface_grain =
        micro_sample(world_coord * grain_frequency + vec2(-17.0, 8.0)).r * grain_fade;
    granular = micro_sample(world_coord * granular_frequency + vec2(42.0, 19.0)).r *
               granular_fade;
    speckle =
        micro_sample(world_coord * speck_frequency + vec2(-63.0, 24.0)).g * speck_fade;
  } else {

    if (grain_fade > k_soi_band_epsilon) {
      surface_grain =
          gradient_noise(world_coord * grain_frequency + vec2(-17.0, 8.0)) * grain_fade;
    }
    if (granular_fade > k_soi_band_epsilon) {
      granular = gradient_noise(world_coord * granular_frequency + vec2(42.0, 19.0)) *
                 granular_fade;
    }
    if (speck_fade > k_soi_band_epsilon) {
      speckle =
          gradient_fbm_with_footprint(world_coord * speck_frequency + vec2(-63.0, 24.0),
                                      coord_footprint * speck_frequency) *
          speck_fade;
    }
  }
#endif

  surface_grain *= mix(1.0, 0.65, tactical);
  granular *= mix(1.0, 0.60, tactical);
  speckle *= mix(1.0, 0.35, tactical);

  surface_grain *= k_soi_terrain_detail_damping;
  granular *= k_soi_terrain_detail_damping;
  speckle *= k_soi_terrain_detail_damping;

  float high_ground = smoothstep(0.8, 4.8, v_world_pos.y);
  float low_ground = 1.0 - smoothstep(0.45, 2.6, v_world_pos.y);
  float drainage_field = clamp(
      moisture_field * 0.60 + (1.0 - meadow_field) * 0.12 + gully_mask * 0.22 +
          low_ground * 0.10 + terrain_cavity * 0.20 - slope * 0.24 + hill_hollow * 0.10,
      0.0,
      1.0);
  float exposure_field = clamp(
      soil_field * 0.44 + (1.0 - moisture_field) * 0.20 + meadow_field * 0.10 +
          high_ground * 0.10 + slope * 0.30 + ridge_mask * 0.12 - gully_mask * 0.18 -
          terrain_cavity * 0.14 + hill_shoulder * 0.07 + mountain_crag * 0.10,
      0.0,
      1.0);
  float material_patch =
      (HAS_NOISE_ATLAS)
          ? baked_noise_detail.g
          : clamp(0.5 + gradient_fbm(world_coord * macro_scale * 2.8 +
                                     domain_warp * 0.58 + vec2(37.0, -61.0)) *
                            0.78,
                  0.0,
                  1.0);
  float grazed_patch = smoothstep(0.36,
                                  0.66,
                                  exposure_field * 0.54 + material_patch * 0.30 +
                                      (1.0 - drainage_field) * 0.16);
  float sparse_cover =
      smoothstep(0.32, 0.62, exposure_field * 0.55 + material_patch * 0.45);

  vec2 flow_down = normal.xz;
  float flow_length = length(flow_down);
  flow_down = (flow_length > 1e-4) ? flow_down / flow_length : vec2(0.0, 1.0);
  vec2 flow_across = vec2(-flow_down.y, flow_down.x);
  const float k_rill_frequency = 1.35;
  const float k_rill_elongation = 0.13;
  vec2 rill_coord = vec2(dot(world_coord, flow_across),
                         dot(world_coord, flow_down) * k_rill_elongation);
  float rill_exposure = smoothstep(0.09, 0.36, slope) *
                        (1.0 - smoothstep(0.58, 0.84, slope)) *
                        band_limit(coord_footprint, k_rill_frequency);
  float rill_strength = rill_exposure * (1.0 - 0.70 * entry_mask) *
                        (1.0 - 0.35 * feature_foot) * (0.50 + 0.50 * exposure_field) *
                        mix(1.0, 0.80, tactical);

  bool rills_resolve = rill_strength > k_soi_band_epsilon;
  float rill_footprint = max(length(fwidth(rill_coord)) * k_rill_frequency, 1e-6);
  float rill_field = 0.0;

  vec2 rill_gradient_raw = vec2(0.0);
#if SOI_SURFACE_DETAIL
  if (HAS_MICRODETAIL) {
    vec4 rill_sample = micro_sample(rill_coord * k_rill_frequency + vec2(9.0, -31.0));
    rill_field = rill_sample.r;
    rill_gradient_raw = rill_sample.ba * k_rill_frequency;
  } else if (rills_resolve) {
    rill_field = gradient_fbm_with_footprint(
        rill_coord * k_rill_frequency + vec2(9.0, -31.0), rill_footprint);
  }
#endif
  float rill_incision = clamp(-rill_field * 1.75, 0.0, 1.0) * rill_strength;
  float rill_interfluve = clamp(rill_field * 1.75, 0.0, 1.0) * rill_strength;

  const float k_mosaic_frequency = 0.24;
  const float k_fleck_frequency = 1.15;
  float mosaic_fade = band_limit(coord_footprint, k_mosaic_frequency);
  float fleck_fade = band_limit(coord_footprint, k_fleck_frequency);
  float mosaic_field = 0.5;
  float fleck_field = 0.5;
#if SOI_SURFACE_DETAIL
  if (HAS_MICRODETAIL) {
    vec2 mosaic_warp = vec2(micro_sample(world_coord * 0.31 + vec2(3.0, 17.0)).r,
                            micro_sample(world_coord * 0.31 - vec2(23.0, 5.0)).r);
    mosaic_field = clamp(0.5 + micro_sample(world_coord * k_mosaic_frequency +
                                            mosaic_warp * 0.90 + vec2(-71.0, 12.0))
                                       .g *
                                   1.35,
                         0.0,
                         1.0);
    fleck_field = clamp(0.5 + micro_sample(world_coord * k_fleck_frequency +
                                           mosaic_warp * 0.35 + vec2(58.0, -44.0))
                                      .g *
                                  1.25,
                        0.0,
                        1.0);
  } else {
    vec2 mosaic_warp = vec2(gradient_noise(world_coord * 0.31 + vec2(3.0, 17.0)),
                            gradient_noise(world_coord * 0.31 - vec2(23.0, 5.0)));
    vec2 mosaic_coord =
        world_coord * k_mosaic_frequency + mosaic_warp * 0.90 + vec2(-71.0, 12.0);
    vec2 fleck_coord =
        world_coord * k_fleck_frequency + mosaic_warp * 0.35 + vec2(58.0, -44.0);
    float mosaic_footprint = max(length(fwidth(mosaic_coord)), 1e-6);
    float fleck_footprint = max(length(fwidth(fleck_coord)), 1e-6);
    if (mosaic_fade > k_soi_band_epsilon) {
      mosaic_field = clamp(
          0.5 + gradient_fbm_with_footprint(mosaic_coord, mosaic_footprint) * 1.35,
          0.0,
          1.0);
    }
    if (fleck_fade > k_soi_band_epsilon) {
      fleck_field =
          clamp(0.5 + gradient_fbm_with_footprint(fleck_coord, fleck_footprint) * 1.25,
                0.0,
                1.0);
    }
  }
#endif
  float mosaic_dry = smoothstep(0.48, 0.78, mosaic_field) * mosaic_fade *
                     (0.55 + 0.45 * exposure_field) * (1.0 - 0.35 * u_moisture_level);
  float mosaic_lush = smoothstep(0.46, 0.74, 1.0 - mosaic_field) * mosaic_fade *
                      (0.50 + 0.50 * drainage_field);
  float ground_scuff = smoothstep(0.52,
                                  0.82,
                                  fleck_field * 0.60 + mosaic_field * 0.22 +
                                      exposure_field * 0.34 - drainage_field * 0.16) *
                       fleck_fade;

  float clump_rise = clumps.w - k_soi_clump_mean;

  float grass_mix = 0.30 + regional_field * 0.36;
  vec3 grass_color = mix(u_grass_primary, u_grass_secondary, grass_mix);
  float green_excess = max(grass_color.g - max(grass_color.r, grass_color.b), 0.0);
  float fertile_green = smoothstep(0.08, 0.24, green_excess);
  grass_color *= mix(vec3(1.0), vec3(0.98, 0.90, 0.96), fertile_green);
  float exposed_ground = smoothstep(0.10, 0.42, slope) + ridge_mask * 0.20;
  float dry_patch = smoothstep(
      0.50, 0.76, exposure_field + biome_dry * 0.08 - u_moisture_level * 0.08);
  dry_patch = clamp(dry_patch + exposed_ground * 0.20, 0.0, 1.0);
  dry_patch *= (1.0 - gully_mask * 0.40);
  grass_color = mix(grass_color, u_grass_dry, dry_patch * 0.64);
  float mountain_upland =
      mountain_surface * smoothstep(3.0, 18.0, v_world_pos.y) * (1.0 - u_snow_coverage);
  vec3 upland_turf = mix(u_grass_dry, u_soil_color, 0.25) * vec3(0.98, 0.96, 0.92);
  grass_color = mix(grass_color, upland_turf, mountain_upland * 0.45);
  grass_color = mix(grass_color, u_grass_dry, sparse_cover * (0.10 + biome_dry * 0.10));
  float lush_patch = smoothstep(0.58, 0.82, drainage_field + u_moisture_level * 0.08);
  lush_patch *= 1.0 - smoothstep(0.16, 0.46, slope);
  grass_color = mix(grass_color, u_grass_secondary * 0.94, lush_patch * 0.18);
  vec3 sun_cured_sward = mix(u_grass_dry, u_soil_color, 0.16);
  vec3 sheltered_sward =
      mix(u_grass_primary, u_grass_secondary, 0.72) * vec3(0.92, 0.98, 1.02);
  grass_color = mix(grass_color,
                    sun_cured_sward,
                    hill_shoulder * sunward_aspect * (0.10 + 0.10 * exposure_field));
  grass_color = mix(grass_color,
                    sheltered_sward,
                    hill_hollow * leeward_aspect * (0.10 + 0.08 * drainage_field));
#if SOI_SURFACE_DETAIL
  vec2 grass_weave_coord = world_coord * 0.16 + domain_warp * 0.12 + 18.0;
  float grass_weave = (HAS_MICRODETAIL) ? micro_sample(grass_weave_coord).g
                                        : gradient_fbm(grass_weave_coord);
#else
  float grass_weave = 0.0;
#endif
  float grass_clumps = smoothstep(0.34, 0.76, thatch_field);

#if SOI_SURFACE_DETAIL
  vec2 sward_coord =
      world_coord * macro_scale * 8.5 + domain_warp * 0.55 + vec2(63.0, -14.0);
  vec2 graze_coord =
      world_coord * macro_scale * 22.0 - domain_warp * 0.40 + vec2(-28.0, 51.0);
  float tussock_fade = band_limit(coord_footprint, 0.90);
  vec2 tussock_coord = world_coord * 0.90 + domain_warp * 0.20 + vec2(-8.0, 33.0);
  float sward_drift = 0.0;
  float graze_drift = 0.0;
  float tussock = 0.0;
  if (HAS_MICRODETAIL) {
    sward_drift = micro_sample(sward_coord).g;
    graze_drift = micro_sample(graze_coord).g;
    tussock = micro_sample(tussock_coord).g * tussock_fade;
  } else {
    sward_drift = gradient_fbm(sward_coord);
    graze_drift = gradient_fbm(graze_coord);
    float tussock_footprint = max(length(fwidth(tussock_coord)), 1e-6);
    if (tussock_fade > k_soi_band_epsilon) {
      tussock =
          gradient_fbm_with_footprint(tussock_coord, tussock_footprint) * tussock_fade;
    }
  }
#else
  float sward_drift = 0.0;
  float graze_drift = 0.0;
  float tussock = 0.0;
#endif

  grass_color *= 0.95 + regional_field * 0.045 + material_patch * 0.045 +
                 grass_clumps * 0.020 + surface_detail * 0.050 + grass_weave * 0.012 +
                 surface_grain * 0.105 + tussock * 0.062 + granular * 0.042 +
                 speckle * 0.022;

  vec2 meadow_coord =
      v_world_pos.xz * k_soi_meadow_frequency + domain_warp * 0.35 + vec2(71.0, -23.0);
  vec2 meadow_fine_coord = meadow_coord * 2.7 + vec2(5.3, 11.9);
  float meadow_broad =
      (HAS_MICRODETAIL) ? micro_sample(meadow_coord).g : gradient_fbm(meadow_coord);
  float meadow_fine = (HAS_MICRODETAIL) ? micro_sample(meadow_fine_coord).g
                                        : gradient_fbm(meadow_fine_coord);
  float meadow_drift = clamp(0.5 + meadow_broad * 0.95 + meadow_fine * 0.62 +
                                 (regional_field - 0.5) * 0.45 +
                                 (exposure_field - drainage_field) * 0.38,
                             0.0,
                             1.0);
  vec3 sunlit_meadow = mix(grass_color, u_grass_dry, k_soi_meadow_cured_share) * 1.05;
  // Cooler grass in the damp hollows, flax and warm ochre on exposed ridges.
  // Follow the same drainage and grazed patches as the blade layer.
  vec3 deep_meadow = mix(grass_color, u_grass_primary, 0.40) * vec3(0.75, 0.84, 0.94);
  sunlit_meadow *= mix(vec3(0.98, 0.96, 0.92), vec3(1.05, 0.98, 0.86), dry_patch);
  vec3 meadow_tone =
      mix(deep_meadow, sunlit_meadow, smoothstep(0.34, 0.66, meadow_drift));
  grass_color = mix(grass_color, meadow_tone, k_soi_meadow_drift_strength);

  vec3 cropped_sward = mix(u_grass_dry, u_grass_primary, 0.45);
  vec3 deep_sward = mix(u_grass_secondary, u_grass_primary, 0.30) * 0.88;
  grass_color =
      mix(grass_color, cropped_sward, grazed_patch * (0.12 + biome_dry * 0.06));
  grass_color = mix(
      grass_color, cropped_sward, clamp(sward_drift * 0.85 + 0.42, 0.0, 1.0) * 0.06);
  grass_color =
      mix(grass_color, deep_sward, clamp(-graze_drift * 0.95 + 0.34, 0.0, 1.0) * 0.05);
  grass_color *= 1.0 + sward_drift * 0.012 + graze_drift * 0.010;

  vec3 blade_shade = mix(u_grass_secondary, u_grass_dry, 0.35);
  grass_color = mix(grass_color, blade_shade, clamp(tussock, 0.0, 1.0) * 0.11);
  grass_color = mix(grass_color, deep_sward, rill_interfluve * 0.10);

  grass_color = mix(grass_color, u_grass_dry, mosaic_dry * 0.40);
  grass_color = mix(grass_color, deep_sward, mosaic_lush * 0.30);
  grass_color *= 1.0 - mosaic_dry * 0.065 + mosaic_lush * 0.050;

  vec2 tuft_coord = world_coord * 0.62 + domain_warp * 0.25 + vec2(-13.0, 29.0);
  vec2 sod_coord = world_coord * 0.17 + domain_warp * 0.40 + vec2(44.0, 8.0);
#if SOI_SURFACE_DETAIL
  float tuft =
      (HAS_MICRODETAIL) ? micro_sample(tuft_coord).g : gradient_fbm(tuft_coord);
#else
  float tuft = 0.0;
#endif
  float sod = (HAS_MICRODETAIL) ? micro_sample(sod_coord).g : gradient_fbm(sod_coord);
  float tuft_light = smoothstep(-0.30, 0.30, tuft);
  float tussock_ground = smoothstep(-0.20, 0.35, -sod + exposure_field * 0.30 - 0.15);
  float tuft_contrast = mix(0.35, 1.0, tussock_ground);
  grass_color *=
      mix(1.0, mix(k_soi_tuft_shadow, k_soi_tuft_light, tuft_light), tuft_contrast);
  vec3 sod_lush = mix(u_grass_secondary, u_grass_primary, 0.45) * 0.90;
  vec3 sod_cured = mix(u_grass_primary, u_grass_dry, 0.62) * 1.04;
  grass_color =
      mix(grass_color,
          mix(sod_lush, sod_cured, smoothstep(-0.28, 0.28, sod + dry_patch * 0.20)),
          k_soi_sod_amount);
  float sward_height = 0.5;
#if SOI_SURFACE_DETAIL
  {
    float steppe =
        clamp(biome_dry * 0.70 + biome_rocky * 0.85 + biome_alpine * 0.45, 0.0, 1.0);
    steppe = clamp(steppe * (0.80 + 0.45 * sparse_cover - 0.30 * lush_patch), 0.0, 1.0);
    float cured =
        clamp(dry_patch * 0.75 + sparse_cover * 0.25, 0.0, 1.0) * (1.0 - steppe);
    float sward_scale = mix(1.0, 0.82, biome_dry) * mix(1.0, 0.88, biome_rocky);
    vec2 sward_coord =
        v_world_pos.xz * k_soi_sward_frequency * sward_scale + domain_warp * 0.30;
    float sward_footprint = max(length(fwidth(sward_coord)), 1e-5);
    float sward_fade = 1.0 - smoothstep(0.065, 0.30, sward_footprint);
    vec3 open_earth = mix(u_soil_color, u_grass_dry, 0.22) *
                      (0.92 + surface_detail * 0.10 + granular * 0.08);
    if (sward_fade > k_soi_band_epsilon) {
      PaintedSward tufts = soi_painted_sward(
          sward_coord, clamp(sward_footprint * 0.9, 0.012, 0.20), steppe);
      float tall_sward = smoothstep(0.30, 0.70, 0.5 + sod * 0.9 - dry_patch * 0.25);
      float strength = sward_fade * mix(0.34, 0.78, tall_sward);
      float lit = max(tufts.tone, 0.0);
      float shaded = max(-tufts.tone, 0.0);
      float value = 1.0 + lit * k_soi_sward_light - shaded * k_soi_sward_dark;
      vec3 crown_color = mix(cropped_sward, sunlit_meadow, 0.5) * 1.06;
      vec3 lush_tuft = mix(deep_sward, crown_color, smoothstep(-0.6, 0.9, tufts.tone));
      vec3 straw_tuft = mix(mix(u_grass_dry, u_soil_color, 0.42) * 0.80,
                            mix(u_grass_dry, vec3(0.86, 0.76, 0.46), 0.45) * 1.14,
                            smoothstep(-0.7, 0.8, tufts.tone));
      vec3 green_tuft = mix(u_grass_primary * 0.74,
                            mix(u_grass_primary, u_grass_secondary, 0.5) * 1.02,
                            smoothstep(-0.7, 0.8, tufts.tone));
      straw_tuft = mix(straw_tuft, green_tuft, step(0.72, tufts.variety));
      vec3 cured_tuft = mix(mix(u_grass_dry, u_grass_primary, 0.40) * 0.86,
                            mix(u_grass_dry, u_grass_secondary, 0.25) * 1.08,
                            smoothstep(-0.7, 0.8, tufts.tone));
      lush_tuft = mix(lush_tuft, cured_tuft, cured * 0.80);
      vec3 tuft_color = mix(lush_tuft, straw_tuft, steppe);
      tuft_color =
          mix(tuft_color, grass_color, (0.35 + 0.30 * tufts.variety) * (1.0 - steppe));
      vec3 painted_tuft =
          mix(grass_color, tuft_color, mix(k_soi_sward_hue, 0.62, steppe)) * value;
      vec3 painted_gap =
          mix(grass_color * (1.0 - k_soi_sward_gap * (1.0 - 0.5 * cured)),
              open_earth,
              steppe * 0.86);
      vec3 painted = mix(painted_gap, painted_tuft, tufts.cover);
      grass_color = mix(grass_color, painted, strength);
      sward_height = mix(0.5, tufts.cover * (0.55 + 0.45 * lit), sward_fade);
    }
    vec2 fine_coord = v_world_pos.xz * k_soi_sward_fine_frequency * sward_scale -
                      domain_warp * 0.45 + vec2(17.0, 9.0);
    float fine_footprint = max(length(fwidth(fine_coord)), 1e-5);
    float fine_fade = 1.0 - smoothstep(0.06, 0.26, fine_footprint);
    if (fine_fade > k_soi_band_epsilon) {
      PaintedSward blades = soi_painted_sward(
          fine_coord, clamp(fine_footprint * 0.9, 0.012, 0.20), steppe * 0.6);
      float value =
          1.0 +
          blades.cover * blades.tone * 0.5 * (k_soi_sward_light + k_soi_sward_dark) -
          (1.0 - blades.cover) * k_soi_sward_gap * 0.6;
      grass_color *= mix(1.0, value, fine_fade * k_soi_sward_fine_amount);
    }
  }
#endif
  float earth_fleck =
      (1.0 - smoothstep(-0.40, -0.20, tuft)) * (0.30 + 0.70 * exposure_field) *
      (1.0 - smoothstep(0.20, 0.50, slope)) * (1.0 - 0.60 * u_moisture_level);

  float damp_patch = smoothstep(0.68, 0.86, drainage_field + u_moisture_level * 0.10);
  damp_patch *= 1.0 - smoothstep(0.16, 0.48, slope);
  float bare_patch = smoothstep(0.46,
                                0.72,
                                exposure_field * 0.66 + material_patch * 0.28 +
                                    surface_detail * 0.06 - u_moisture_level * 0.05);
  bare_patch *= 1.0 - smoothstep(0.26, 0.60, slope);
  float worn_patch = smoothstep(0.46,
                                0.70,
                                exposure_field * 0.40 + grazed_patch * 0.30 +
                                    soil_field * 0.18 + (1.0 - moisture_field) * 0.12);
  worn_patch *= 1.0 - smoothstep(0.10, 0.30, slope);
  float soil_width = max(0.04, 1.0 / max(u_soil_blend_sharpness, 0.25));
  float lowland_soil = 1.0 - smoothstep(u_soil_blend_height - soil_width,
                                        u_soil_blend_height + soil_width,
                                        v_world_pos.y);

  float soil_mix = bare_patch * 0.70;
  soil_mix = max(soil_mix, sparse_cover * (0.24 + biome_dry * 0.18));
  soil_mix = max(soil_mix, worn_patch * (0.28 + biome_dry * 0.26));
  // On wet forest floors, exposed mud follows the drainage pattern.
  float mud_hollow = smoothstep(0.46, 0.61, moisture_field + understory_patch * 0.17);
  soil_mix = max(soil_mix, mud_hollow * biome_forest * u_moisture_level * 0.82);
  if (u_ground_type == k_soil_fertile) {
    // Dark loam, but never in furrows: only a field is ploughed.
    float loam = smoothstep(0.44, 0.60, soil_field + worn_breakup * 0.10) *
                 (1.0 - smoothstep(0.06, 0.18, slope));
    soil_mix = max(soil_mix, loam * 0.24);
  }
  soil_mix = max(soil_mix, damp_patch * (0.22 + 0.14 * u_moisture_level));
  soil_mix = max(soil_mix, lowland_soil * (0.08 + 0.15 * u_moisture_level));
  float deposited_soil = gully_mask * (1.0 - smoothstep(0.08, 0.32, slope)) *
                         (0.14 + 0.14 * gully_response);
  soil_mix = max(soil_mix, deposited_soil);
  soil_mix = max(soil_mix, rill_incision * 0.34);
  soil_mix = max(soil_mix, ground_scuff * 0.32);
  soil_mix = max(soil_mix, earth_fleck * k_soi_earth_fleck_amount);
  soil_mix = max(soil_mix, hill_shoulder * sunward_aspect * ground_scuff * 0.18);
  soil_mix = max(soil_mix, foot_shelter * (0.15 + u_soil_foot_height));
  float level_ground = 1.0 - smoothstep(0.018, 0.075, slope);
  soil_mix *= mix(1.0, 0.88, level_ground);
  float toe_soil =
      min(entry_toe * max(u_screen_toe_mul, 0.0), max(u_screen_toe_clamp, 0.0));
  soil_mix = max(soil_mix,
                 entry_signal * 0.26 + entry_face * 0.06 + entry_shelter * 0.03 +
                     entry_toe * 0.012 + toe_soil);
  float slope_band =
      smoothstep(0.06, 0.22, slope) * (1.0 - smoothstep(0.42, 0.66, slope));
  float slope_soil =
      slope_band *
      (0.22 + 0.16 * ridge_mask + 0.10 * exposure_field + slope_soil_breakup * 0.55) *
      (1.0 - 0.60 * entry_core) * (1.0 - 0.50 * gully_mask);
  soil_mix = max(soil_mix, slope_soil);
  soil_mix = max(soil_mix, talus_apron * (0.30 + 0.25 * talus_breakup));
  // Earth shows in the hollows of the sward first, and never as a brown breath over it.
  soil_mix = clamp(broken_edge(soil_mix, -clump_rise * 0.9 - 0.06), 0.0, 1.0) * 0.86;
  float dry_soil_share =
      level_ground * (0.30 - 0.22 * max(biome_fertile, biome_forest));
  vec3 ground_soil = biome_earth(mix(u_soil_color, u_grass_dry, dry_soil_share),
                                 0.5 + slope_soil_breakup);
  vec3 varied_soil =
      ground_soil * (1.0 + surface_detail * 0.055 + surface_grain * 0.070 +
                     granular * 0.055 + speckle * 0.030);
  vec3 compacted_entry_earth = mix(u_soil_color, u_grass_dry, 0.18);
  varied_soil =
      mix(varied_soil, compacted_entry_earth, entry_signal * 0.34 + entry_face * 0.08);
  varied_soil *= 1.0 - damp_patch * u_moisture_level * 0.16;
  vec3 soil_blend = mix(grass_color, varied_soil, soil_mix);
  vec3 sediment_color = mix(u_soil_color, u_grass_dry, 0.30);
  soil_blend = mix(soil_blend,
                   sediment_color,
                   clamp(deposited_soil + foot_shelter * 0.12, 0.0, 1.0) * 0.24);
  float litter_patch = smoothstep(
      0.50, 0.74, thatch_field * 0.52 + soil_field * 0.30 + moisture_field * 0.18);
  vec3 litter_color = mix(u_soil_color * 0.70, u_grass_dry * 0.62, meadow_field);
  soil_blend = mix(soil_blend, litter_color, litter_patch * biome_forest * 0.25);
  float fertile_sward = smoothstep(0.42,
                                   0.72,
                                   moisture_field * 0.64 + meadow_field * 0.20 +
                                       (1.0 - soil_field) * 0.16);
  soil_blend = mix(soil_blend,
                   mix(u_grass_primary, u_grass_secondary, 0.68),
                   fertile_sward * biome_fertile * 0.16 * (1.0 - soil_mix));

  float rock_threshold = clamp(u_slope_rock_threshold, 0.08, 0.88);
  float rock_width = mix(0.19, 0.07, clamp(u_slope_rock_sharpness / 8.0, 0.0, 1.0));
  float rock_mask = smoothstep(rock_threshold, rock_threshold + rock_width, slope);
  vec2 rock_breakup_coord = world_coord * 0.19 + vec2(11.0, -23.0);
  float rock_breakup = ((HAS_MICRODETAIL) ? micro_sample(rock_breakup_coord).g
                                          : gradient_fbm(rock_breakup_coord)) *
                           0.5 +
                       0.5;
  rock_mask = clamp(
      rock_mask + (rock_breakup - 0.54) * u_rock_detail_strength * 0.38, 0.0, 1.0);
  rock_mask = clamp(rock_mask + (u_rock_exposure - 0.3) * 0.20 +
                        ridge_mask * 0.16 * ridge_response,
                    0.0,
                    1.0);
  float weathered_exposure = smoothstep(0.34, 0.70, rock_breakup + ridge_mask * 0.10);
  rock_mask = clamp(rock_mask + biome_alpine * weathered_exposure * 0.09, 0.0, 1.0);
  float hill_outcrop = hill_body * weathered_exposure *
                       (hill_crown * 0.18 + hill_shoulder * 0.10) *
                       smoothstep(0.035, 0.18, slope);
  rock_mask =
      clamp(rock_mask + hill_outcrop + hill_face * (0.34 + weathered_exposure * 0.32),
            0.0,
            1.0);

  float outcrop_break =
      smoothstep(-0.18, 0.22, slope_soil_breakup + (rock_breakup - 0.5) * 0.6);
  rock_mask *= mix(1.0,
                   0.45 + 0.75 * outcrop_break,
                   hill_surface * (1.0 - smoothstep(0.55, 0.80, slope)));

  float mountain_altitude = smoothstep(1.8, 8.5, v_world_pos.y);
  float mountain_face =
      mountain_surface * mountain_altitude * smoothstep(0.025, 0.14, slope);
  float mountain_shoulders = mountain_surface * smoothstep(7.0, 15.0, v_world_pos.y) *
                             smoothstep(0.012, 0.085, slope);
  float mountain_scree = mountain_surface * smoothstep(0.28, 0.86, feature_foot) *
                         smoothstep(0.025, 0.20, slope) *
                         (1.0 - smoothstep(0.52, 0.80, slope)) *
                         (0.55 + 0.45 * weathered_exposure);
  rock_mask = max(rock_mask,
                  clamp(mountain_face * (0.70 + weathered_exposure * 0.25) +
                            mountain_shoulders * 0.28 + mountain_scree * 0.34,
                        0.0,
                        0.96));
  rock_mask *= mix(weathered_exposure, 1.0, smoothstep(0.10, 0.34, slope));
  rock_mask *= (1.0 - 0.55 * entry_shelter) * (1.0 - 0.30 * foot_shelter);
  rock_mask *= smoothstep(0.010, 0.050, slope);
  // Loose stone also breaks through on level rocky ground.
  float scree_patch = smoothstep(0.44, 0.60, rock_breakup + talus_breakup * 0.32);
  rock_mask = max(rock_mask, biome_rocky * scree_patch * u_rock_exposure);
  float mountain_outcrop =
      mountain_surface * smoothstep(1.5, 7.0, v_world_pos.y) *
      smoothstep(0.62, 0.76, rock_breakup + ridge_mask * 0.18 + mountain_upland * 0.12);
  rock_mask = max(rock_mask, mountain_outcrop * 0.75);
  rock_mask *= 1.0 - soil_mix * 0.55;

  float cliff_ragged = (rock_breakup - 0.5) * 0.14 + slope_soil_breakup * 0.07;
  float cliff_face = smoothstep(k_soi_cliff_start,
                                k_soi_cliff_start + k_soi_cliff_width,
                                slope + cliff_ragged) *
                     (1.0 - 0.80 * entry_core);

  rock_mask *= mix(1.0 - k_soi_flank_turf * hill_surface, 1.0, cliff_face);
  rock_mask = max(rock_mask, cliff_face * k_soi_cliff_rock);

  float wall_blend = smoothstep(0.28, 0.72, slope);
  // A cliff in a height field still leans back, so its face is read from the side
  // long before the surface is truly upright.
  vec3 projection_weights =
      pow(abs(normal) * vec3(1.0, mix(1.0, 0.45, cliff_face), 1.0), vec3(8.0));
  projection_weights /= max(dot(projection_weights, vec3(1.0)), 1e-5);
  // Taper the least visible projection smoothly before skipping its samples.
  projection_weights *= smoothstep(vec3(k_soi_projection_epsilon * 0.5),
                                   vec3(k_soi_projection_epsilon * 1.5),
                                   projection_weights);
  projection_weights /= max(dot(projection_weights, vec3(1.0)), 1e-5);
  RockProjection top_projection =
      level_rock_projection(world_coord, flow_across, flow_down, world_dx, world_dy);
  vec3 rock_color = soil_blend;
  float strata_ledge = 0.0;
  vec3 facet_relief = vec3(0.0);

  if (rock_mask > k_soi_rock_epsilon) {
    RockPattern pattern = rock_pattern_zero();
    if (projection_weights.y > 0.0) {
      pattern =
          rock_pattern_add(pattern,
                           sample_rock_pattern(top_projection, height_derivatives),
                           projection_weights.y);
    }
    if (projection_weights.x > 0.0) {
      pattern =
          rock_pattern_add(pattern,
                           sample_rock_pattern(side_x_projection, height_derivatives),
                           projection_weights.x);
    }
    if (projection_weights.z > 0.0) {
      pattern =
          rock_pattern_add(pattern,
                           sample_rock_pattern(side_z_projection, height_derivatives),
                           projection_weights.z);
    }
    float fracture = pattern.fracture;
    float chipping = pattern.chipping;
    float rock_detail = pattern.detail;
    float rock_grain = pattern.grain;
    float rock_value = clamp(0.44 + rock_detail * 0.48 + rock_grain * 0.12, 0.0, 1.0);
    rock_color = mix(u_rock_low, u_rock_high, rock_value);
    vec3 mountain_rock =
        mix(u_rock_low * 0.76, u_rock_high * 0.91, smoothstep(0.20, 0.86, rock_value));
    float mountain_material =
        clamp(mountain_face * 0.86 + mountain_shoulders * 0.48, 0.0, 0.94);
    rock_color = mix(rock_color, mountain_rock, mountain_material);
    vec3 hill_earth = mix(u_soil_color * 0.96,
                          mix(u_rock_low, u_rock_high, rock_value) * 1.04,
                          0.38 + weathered_exposure * 0.30);
    rock_color = mix(rock_color, hill_earth, hill_face * 0.72);
    facet_relief = pattern.facet_tilt * mix(0.35, 1.0, max(cliff_face, mountain_face));
    vec3 cliff_stone =
        mix(u_rock_low,
            u_rock_high,
            clamp(0.40 * rock_value + 0.42 * pattern.facet_tone, 0.0, 1.0));
    cliff_stone =
        mix(cliff_stone, mix(u_soil_color, u_grass_dry, 0.6), k_soi_cliff_warmth) *
        k_soi_cliff_tone;

    float cold_rock = biome_alpine * clamp(u_snow_coverage, 0.0, 1.0);
    vec3 crag = vec3(dot(cliff_stone, vec3(0.299, 0.587, 0.114)));
    cliff_stone = mix(
        cliff_stone, mix(cliff_stone, crag, 0.60) * k_soi_snow_crag_tone, cold_rock);
    rock_color =
        mix(rock_color, cliff_stone, cliff_face * (1.0 - 0.55 * mountain_surface));
    float face_weight = smoothstep(0.22, 0.62, slope);
    rock_color *=
        1.0 + pattern.bedding * (0.16 + 0.10 * mountain_surface) * face_weight;
    float weather_streak = smoothstep(0.05, 0.45, pattern.streak) * face_weight;
    rock_color *= 1.0 - weather_streak * 0.22;
    rock_color = mix(rock_color,
                     rock_color * vec3(1.06, 1.0, 0.90),
                     smoothstep(-0.30, -0.05, -pattern.streak) * face_weight * 0.35);
    rock_color *= 1.0 - fracture * (0.060 + 0.075 * u_rock_detail_strength) *
                            mix(0.35, 1.0, face_weight) *
                            (1.0 + k_soi_cliff_joint * cliff_face);
    rock_color *= 1.0 + (rock_detail * k_soi_cliff_block_tone) * cliff_face;
    // Turf hangs over the edge of a face in tongues: its clumps hold on longest, and
    // the stone shows first where it breaks.
    float turf_edge = 4.0 * rock_mask * (1.0 - rock_mask);
    float stone_emerges =
        rock_mask + ((pattern.facet_tone - 0.5) * 0.24 + (0.5 - pattern.scrub) * 0.55 -
                     clump_rise * 0.9) *
                        turf_edge;
    rock_mask = mix(rock_mask,
                    smoothstep(0.36, 0.64, stone_emerges),
                    max(cliff_face, hill_surface * smoothstep(0.1, 0.4, slope)));
    // Where a face leans back soil gathers on it, and grass takes the shelf.
    float shelf =
        smoothstep(0.50,
                   0.66,
                   pattern.scrub * 0.72 + clump_rise * 0.7 - pattern.fracture * 0.10 +
                       0.26 * (1.0 - smoothstep(0.30, 0.62, slope)));
    rock_mask *= 1.0 - shelf * k_soi_ledge_turf * hill_surface *
                           (1.0 - smoothstep(0.55, 0.80, slope));
    rock_color *= 1.0 - chipping * (0.045 + 0.050 * u_rock_detail_strength);
    rock_color *= 1.0 + rock_grain * 0.075;
    vec3 scree_color = mix(u_rock_low, u_soil_color, 0.24) * (0.90 + 0.14 * rock_value);
    rock_color = mix(rock_color, scree_color, mountain_scree * 0.42);
    StrataLook strata =
        rock_strata(world_coord,
                    smoothstep(0.14, 0.46, slope) * max(cliff_face, mountain_surface),
                    mountain_surface);
    rock_color *= strata.tone;
    strata_ledge = strata.ledge;
    float crag_shadow = mountain_crag * gully_mask * (0.35 + 0.65 * leeward_aspect);
    rock_color *= 1.0 - crag_shadow * 0.14;

    float ledge = 1.0 - smoothstep(0.30, 0.68, slope);
    float scrub = smoothstep(0.52,
                             0.86,
                             pattern.scrub * 0.62 + fracture * 0.26 + ledge * 0.28 -
                                 high_ground * 0.18);
    vec3 lichen = mix(u_grass_dry, u_grass_secondary, 0.55) * 0.62;
    rock_color = mix(rock_color, lichen, scrub * 0.34 * (1.0 - u_snow_coverage * 0.6));
  }

  vec3 terrain_color = mix(soil_blend, biome_slate(rock_color), rock_mask);

  float talus_weight = talus_apron * (1.0 - rock_mask * 0.6) *
                       (1.0 - 0.6 * clamp(u_snow_coverage, 0.0, 1.0)) *
                       (1.0 - 0.6 * entry_core);
  if (talus_weight > 0.003) {
    float scree_fade = band_limit(coord_footprint, 0.7);
    float scree_stones = 0.0;
    if (scree_fade > k_soi_band_epsilon) {
      vec2 scree_cells = cellular_distances(world_coord * 0.7 + vec2(13.0, -29.0));
      scree_stones = (1.0 - smoothstep(0.18, 0.46, scree_cells.x)) * scree_fade;
    }
    vec3 stony_soil = mix(u_soil_color, u_rock_low, 0.50);
    vec3 talus_soil = mix(terrain_color, stony_soil, 0.60) * 0.97;
    vec3 talus_stone = mix(u_rock_low, u_rock_high, 0.45 + 0.30 * scree_stones);
    vec3 talus_color = mix(talus_soil, talus_stone, 0.12 + 0.38 * scree_stones);
    float talus_patch = smoothstep(-0.16, 0.22, talus_breakup);
    terrain_color = mix(terrain_color,
                        talus_color,
                        clamp(talus_weight * (0.35 + 0.85 * talus_patch), 0.0, 1.0) *
                            k_soi_talus_amount);
  }

  float crack_fade = band_limit(coord_footprint, 2.6);
  if (u_crack_intensity > 0.01 && crack_fade > k_soi_band_epsilon) {
    vec2 crack_warp = vec2(gradient_noise(world_coord * 0.9 + vec2(4.0, -13.0)),
                           gradient_noise(world_coord * 0.9 + vec2(-21.0, 6.0)));
    vec2 crack_cells = cellular_distances(world_coord * 2.6 + crack_warp * 0.55);
    float vein = 1.0 - smoothstep(0.010, 0.075, crack_cells.y - crack_cells.x);
    float crack_pattern = vein * crack_fade;
    crack_pattern *= (1.0 - slope * 0.8) * (0.35 + 0.65 * dry_patch);
    crack_pattern *= 1.0 - damp_patch * 0.75;
    float crack_darkening = 1.0 - crack_pattern * u_crack_intensity * 0.35;
    terrain_color *= crack_darkening;
  }

  float snow_cover = 0.0;
  vec2 snow_drift_gradient = vec2(0.0);
  if (u_ground_type == k_alpine_mix && u_snow_coverage > 0.01) {
    vec2 alpine_large_coord =
        world_coord * 0.042 + domain_warp * 0.35 + vec2(123.0, 456.0);
    vec2 alpine_small_coord =
        world_coord * 0.32 - domain_warp * 0.18 + vec2(-89.0, 201.0);
    float alpine_snow_large =
        clamp(0.5 + ((HAS_MICRODETAIL) ? micro_sample(alpine_large_coord).g
                                       : gradient_fbm(alpine_large_coord)) *
                        0.78,
              0.0,
              1.0);
    float alpine_snow_small =
        clamp(0.5 + ((HAS_MICRODETAIL) ? micro_sample(alpine_small_coord).g
                                       : gradient_fbm(alpine_small_coord)) *
                        0.58,
              0.0,
              1.0);
    float alpine_height_bias = smoothstep(0.4, 7.5, v_world_pos.y);
    vec2 alpine_fine_coord = world_coord * 1.15 + vec2(37.0, -12.0);
    float alpine_fine = (HAS_MICRODETAIL) ? micro_sample(alpine_fine_coord).g
                                          : gradient_fbm(alpine_fine_coord);
    float alpine_aspect =
        (leeward_aspect - sunward_aspect) * smoothstep(0.015, 0.12, slope);
    // The snow lies as one cover that opens in a few broad clearings. Many small holes
    // in it read as stains.
    float alpine_snow_field = 0.58 + (alpine_snow_large - 0.5) * 0.50 +
                              (alpine_snow_small - 0.5) * 0.09 + alpine_fine * 0.05 +
                              alpine_aspect * 0.24 + terrain_cavity * 0.14 +
                              gully_mask * 0.08 + alpine_height_bias * 0.05 -
                              low_ground * 0.06 - ridge_mask * 0.06;
    float alpine_cover = clamp(u_snow_coverage, 0.0, 1.0);
    float alpine_snow_shift = alpine_cover * mix(0.28, 0.40, alpine_cover);
    float alpine_snow_core = smoothstep(
        0.60 - alpine_snow_shift, 0.74 - alpine_snow_shift, alpine_snow_field);
    float alpine_snow_thin = smoothstep(
        0.46 - alpine_snow_shift, 0.66 - alpine_snow_shift, alpine_snow_field);
    float alpine_snow_accumulation =
        max(alpine_snow_core, alpine_snow_thin * 0.38 * (1.15 - tuft_light * 0.70));

    float alpine_snow_slope_retention =
        1.0 - smoothstep(0.16 + alpine_cover * 0.10, 0.42 + alpine_cover * 0.10, slope);
    float alpine_snow_shelter = 0.86 + terrain_cavity * 0.20;
    float alpine_snow_depth = mix(alpine_cover, 1.0, alpine_cover);
    float alpine_snow_mask = clamp(
        alpine_snow_accumulation * alpine_snow_depth *
            mix(mix(0.68, 1.0, alpine_cover * alpine_cover), 1.38, alpine_height_bias) *
            alpine_snow_slope_retention * alpine_snow_shelter,
        0.0,
        mix(0.88, 0.96, alpine_cover * alpine_cover));
    vec3 alpine_snow_color = u_snow_color * vec3(0.94, 0.97, 1.01) *
                             (0.96 + surface_detail * 0.030 + surface_grain * 0.018);
    alpine_snow_color = mix(alpine_snow_color * vec3(0.86, 0.85, 0.82),
                            alpine_snow_color,
                            alpine_snow_core);
    {

      float drift_fade = band_limit(coord_footprint, k_soi_snow_drift_frequency * 4.0);
      vec2 drift_coord = world_coord * k_soi_snow_drift_frequency + domain_warp * 0.9 +
                         vec2(14.0, -52.0);
      vec4 drift = (HAS_MICRODETAIL) ? micro_sample(drift_coord)
                                     : vec4(gradient_noise(drift_coord), 0.0, 0.0, 0.0);
      float settled =
          alpine_snow_core * (1.0 - smoothstep(0.10, 0.30, slope)) * drift_fade;
      snow_drift_gradient = drift.ba * k_soi_snow_drift_frequency * settled;
      float hollow = 1.0 - smoothstep(-0.34, -0.02, drift.r);
      float crest = smoothstep(0.04, 0.36, drift.r);
      alpine_snow_color *= 1.0 + (crest * 0.030 - hollow * 0.045) * settled;
      alpine_snow_color = mix(alpine_snow_color,
                              alpine_snow_color * k_soi_snow_hollow_tone,
                              hollow * 0.55 * settled);
#if SOI_SURFACE_DETAIL
      float crust_fade = band_limit(coord_footprint, k_soi_snow_crust_frequency);
#else
      float crust_fade = 0.0;
#endif
      if (crust_fade > k_soi_band_epsilon) {

        vec2 crust = cellular_distances(world_coord * k_soi_snow_crust_frequency +
                                        domain_warp * 0.6 + vec2(-7.0, 19.0));
        float scale_edge = 1.0 - smoothstep(0.02, 0.16, crust.y - crust.x);
        alpine_snow_color *= 1.0 - scale_edge * 0.035 * crust_fade * alpine_snow_core;
      }
      float tuft_poke = smoothstep(0.55, 0.95, sward_height) *
                        (1.0 - alpine_snow_core * k_soi_snow_tuft_burial);
      alpine_snow_mask *= 1.0 - tuft_poke * 0.85;
    }

    // Turf that has lain under snow comes out bleached, not summer green.
    vec3 winter_turf = mix(terrain_color, u_grass_dry * 0.80, k_soi_snow_turf_bleach);
    terrain_color = mix(terrain_color,
                        winter_turf * k_soi_snow_frozen_ground,
                        alpine_cover * (1.0 - rock_mask));
    terrain_color *= 1.0 - 0.16 * alpine_snow_thin * (1.0 - alpine_snow_core);

    float snow_ragged = alpine_snow_small + alpine_fine * 0.35;
    float ledge_snow = strata_ledge * alpine_cover *
                       (1.0 - alpine_snow_slope_retention) * k_soi_snow_ledge_amount;
    alpine_snow_mask *= 1.0 - k_soi_snow_cliff_shed * cliff_face;
    // Gullies and gentler faces of a mountain carry snow long after its ribs shed it.
    float couloir = mix(0.28, 1.0, gully_mask) *
                    (1.0 - smoothstep(0.40, 0.66, slope + (snow_ragged - 0.5) * 0.22));
    alpine_snow_mask = max(max(alpine_snow_mask, ledge_snow),
                           mountain_surface * alpine_cover * couloir * 0.95);
    float exposed_face = alpine_cover * (1.0 - alpine_snow_slope_retention);
    terrain_color *= mix(vec3(1.0), vec3(0.72, 0.75, 0.79), exposed_face);
    terrain_color = mix(terrain_color, alpine_snow_color, alpine_snow_mask);
    snow_cover = max(snow_cover, alpine_snow_mask);
  }

  if (u_snow_coverage > 0.01) {
    float snowline = mix(13.5, 5.5, clamp(u_snow_coverage, 0.0, 1.0)) +
                     (regional_field - 0.5) * 1.8 + surface_detail * 0.45;
    vec2 snow_edge_coord = world_coord * macro_scale * 5.4 + vec2(-34.0, 57.0);
    float snow_edge_noise = (HAS_MICRODETAIL) ? micro_sample(snow_edge_coord).g
                                              : gradient_fbm(snow_edge_coord);
    float altitude_snow =
        smoothstep(snowline, snowline + 2.8, v_world_pos.y) + snow_edge_noise * 0.08;
    altitude_snow = clamp(altitude_snow, 0.0, 1.0);
    float snow_shelf = 1.0 - smoothstep(0.08, 0.30, slope);
    float crest_snow = smoothstep(0.42, 0.82, ridge_mask);
    float high_summit = smoothstep(snowline + 1.4, snowline + 4.2, v_world_pos.y);
    float snow_retention =
        max(0.025 + 0.62 * snow_shelf, crest_snow * (0.58 + 0.16 * snow_shelf));
    snow_retention = max(snow_retention, high_summit * (0.62 + 0.16 * snow_shelf));
    snow_retention = max(snow_retention, gully_mask * 0.16 * (1.0 - slope));
    float wind_deposit =
        0.78 +
        0.22 * smoothstep(0.34, 0.72, moisture_field * 0.55 + material_patch * 0.45);
    wind_deposit *= 0.92 + terrain_cavity * 0.38;
    wind_deposit *= 0.90 + leeward_aspect * slope * 0.18;
    vec2 snow_break_coord = world_coord * 0.42 + vec2(-19.0, 61.0);
    float snow_break = (HAS_MICRODETAIL) ? micro_sample(snow_break_coord).g
                                         : gradient_fbm(snow_break_coord);
    float steep_shed =
        1.0 - smoothstep(0.30 + snow_break * 0.16, 0.52 + snow_break * 0.16, slope);
    snow_retention *= steep_shed;
    float snow_mask = mountain_surface * altitude_snow * snow_retention * wind_deposit *
                      u_snow_coverage * 1.85;
    snow_mask = smoothstep(0.18, 0.62, snow_mask + snow_break * 0.22) * 0.97;

    vec3 snow_tinted =
        u_snow_color * (0.97 + surface_detail * 0.045 + surface_grain * 0.025);
    terrain_color = mix(terrain_color, snow_tinted, snow_mask);
    snow_cover = max(snow_cover, snow_mask);
  }

#if SOI_SURFACE_DETAIL
  float hue_field =
      (HAS_NOISE_ATLAS)
          ? baked_noise_detail.b
          : gradient_fbm(world_coord * k_soi_terrain_hue_scale + vec2(61.0, -37.0));
#else
  float hue_field = 0.5;
#endif
  vec3 hue_shift = mix(k_soi_terrain_hue_cool,
                       k_soi_terrain_hue_warm,
                       smoothstep(0.35, 0.65, hue_field));
  terrain_color *= mix(vec3(1.0), hue_shift, k_soi_terrain_hue_amount);

#if SOI_SURFACE_DETAIL
  float earth_field = (HAS_NOISE_ATLAS)
                          ? baked_noise_detail.a
                          : gradient_fbm(world_coord * k_soi_terrain_earth_scale +
                                         domain_warp * 0.6 + vec2(-83.0, 29.0));
#else
  float earth_field = 0.0;
#endif

  float clearing_dryness = 1.0 - clamp(u_moisture_level, 0.0, 1.0);
  float worn_ground = smoothstep(0.22, 0.56, earth_field) * (1.0 - rock_mask) *
                      (1.0 - u_snow_coverage) * clamp(1.0 - slope * 1.5, 0.0, 1.0);
  worn_ground *= 0.40 + 0.80 * smoothstep(-0.22, 0.22, worn_breakup);
  worn_ground *= (1.0 - snow_cover) * mix(0.60, 1.0, clearing_dryness) *
                 (1.0 - terrain_cavity * 0.25);
  worn_ground = broken_edge(worn_ground, -clump_rise * 0.9);

  float grass_cover = (1.0 - rock_mask) * (1.0 - soil_mix) * (1.0 - snow_cover);
  float cured =
      smoothstep(0.47, 0.80, meadow_drift + biome_dry * 0.08 - drainage_field * 0.18);

  float mosaic_ragged = (thatch_field - 0.5) * k_soi_mosaic_ragged +
                        worn_breakup * 0.05 + clump_rise * k_soi_mosaic_clumps;
  float mosaic_dry_bias = biome_dry * 0.048 + biome_rocky * 0.012 +
                          biome_alpine * 0.010 - biome_forest * 0.025 -
                          (u_moisture_level - 0.5) * 0.024;
  float straw_field = meadow_field * 0.58 + regional_field * 0.24 +
                      (1.0 - moisture_field) * 0.18 + mosaic_ragged +
                      (exposure_field - drainage_field) * 0.05 + mosaic_dry_bias;
  float straw_patch = smoothstep(k_soi_mosaic_straw_edge,
                                 k_soi_mosaic_straw_edge + k_soi_mosaic_edge_width,
                                 straw_field);
  float deep_field = moisture_field * 0.56 + (1.0 - meadow_field) * 0.24 +
                     (1.0 - regional_field) * 0.20 - mosaic_ragged - mosaic_dry_bias;
  float deep_patch = smoothstep(k_soi_mosaic_deep_edge,
                                k_soi_mosaic_deep_edge + k_soi_mosaic_edge_width,
                                deep_field) *
                     (1.0 - straw_patch);
  float mosaic_level = 1.0 - smoothstep(0.10, 0.30, slope);
  float bare_field = soil_field * 0.56 + material_patch * 0.30 + earth_field * 0.14 +
                     understory_patch * 0.05 + mosaic_dry_bias * 0.5 -
                     clump_rise * k_soi_mosaic_clumps;
  float bare_patch_edge =
      smoothstep(k_soi_mosaic_bare_edge, k_soi_mosaic_bare_edge + 0.065, bare_field) *
      mosaic_level * (1.0 - 0.75 * forest_cover);

  float in_map = 1.0 - step(0.5, u_horizon_dressing);
  straw_patch *= in_map;
  deep_patch *= in_map;
  bare_patch_edge *= in_map;
  cured = max(cured * 0.10, straw_patch);
  terrain_color = mix(terrain_color,
                      u_grass_dry * k_soi_mosaic_straw_tone,
                      straw_patch * grass_cover * k_soi_mosaic_straw_amount);
  terrain_color = biome_grass_color(terrain_color, u_ground_type, cured, grass_cover);
  vec3 lush_stand = biome_grass_color(
      mix(u_grass_primary, u_grass_secondary, 0.35), u_ground_type, 0.0, 1.0);
  vec3 deep_sward_color =
      mix(terrain_color, lush_stand, k_soi_mosaic_deep_green) * k_soi_mosaic_deep_tone;
  terrain_color = mix(terrain_color,
                      deep_sward_color,
                      deep_patch * grass_cover * k_soi_mosaic_deep_amount);
  vec3 scuffed_earth = mix(u_soil_color, u_grass_dry, 0.48) * k_soi_mosaic_bare_tone *
                       (0.94 + 0.12 * smoothstep(-0.25, 0.25, talus_breakup));
  terrain_color = mix(terrain_color,
                      scuffed_earth,
                      bare_patch_edge * grass_cover * k_soi_mosaic_bare_amount);

  float flower_amount =
      grass_cover * in_map * mosaic_level * (1.0 - 0.75 * forest_cover) *
      (1.0 - bare_patch_edge) * (1.0 - worn_ground) *
      (1.0 - 0.35 * biome_dry - 0.45 * biome_rocky) *
      (1.0 - min(1.0, max(road_verge, max(yard_ground, tilled_ground)))) *
      smoothstep(0.02, 0.10, clumps.w);
  vec3 worn_color =
      biome_earth(mix(u_grass_dry, u_soil_color, 0.48), 0.5 + worn_breakup) * 0.94;
  terrain_color =
      mix(terrain_color, worn_color, worn_ground * k_soi_terrain_earth_amount);
  float open_ground = (1.0 - rock_mask) * (1.0 - 0.55 * u_snow_coverage);
  float forest_floor = forest_cover * open_ground;
  if (forest_floor + forest_margin > 0.002) {
    float litter = gradient_noise(world_coord * 0.9 + vec2(13.0, -7.0)) * 0.5 + 0.5;
    float moss_patch = smoothstep(-0.22, 0.24, understory_patch);
    vec3 understory =
        mix(terrain_color, mix(u_grass_secondary, u_grass_primary, 0.40), 0.45) *
        vec3(0.74, 0.82, 0.68);
    vec3 needle_litter =
        mix(terrain_color, mix(u_soil_color, u_grass_dry, 0.35), 0.55) *
        vec3(0.84, 0.76, 0.64);
    float litter_share = clamp(0.30 + 0.22 * biome_dry + 0.10 * biome_rocky -
                                   0.12 * biome_fertile + (1.0 - moss_patch) * 0.30,
                               0.0,
                               0.85);
    vec3 floor_color = mix(understory, needle_litter, litter_share);
    floor_color *= 0.86 + 0.20 * litter;
    terrain_color =
        mix(terrain_color, floor_color, forest_floor * k_soi_forest_floor_amount);
    vec3 scrub_sward =
        mix(terrain_color, mix(u_grass_secondary, u_grass_primary, 0.50), 0.40) *
        vec3(0.70, 0.82, 0.66);
    terrain_color =
        mix(terrain_color,
            scrub_sward,
            forest_margin * (1.0 - forest_floor) * open_ground *
                smoothstep(-0.20, 0.20, understory_patch) * k_soi_forest_margin_amount);
  }
  vec2 farm_gradient = vec2(0.0);
  float farm_occlusion = 1.0;
  if (tilled_ground > 0.01) {
    float farm_px = max(length(fwidth(v_world_pos.xz)), 1e-4);
    FarmCover farm = farm_cover(terrain_color, v_world_pos.xz, farm_px, tilled_ground);
    terrain_color = farm.color;
    farm_gradient = farm.gradient;
    farm_occlusion = farm.occlusion;
  }
  vec2 paving_gradient = vec2(0.0);
  float paving_occlusion = 1.0;
  float worn_stone = 0.0;
  // Let patches of grass run into the verge. Use the existing filtered
  // turf field so the worn shoulder follows the tussocks as the view recedes.
  float encroachment = clamp(0.65 * tuft + 0.45 * graze_drift + 0.3 * sod, -0.5, 0.5);
  float verge_reach =
      clamp(0.57 + verge_drift * 0.64 + verge_breakup * 0.38 + encroachment * 0.33,
            0.18,
            0.82);
  float verge_shape = smoothstep(verge_reach - 0.18, verge_reach + 0.18, road_verge);
  float verge_weight = verge_shape * (1.0 - rock_mask * 0.7) *
                       (1.0 - 0.45 * clamp(u_snow_coverage, 0.0, 1.0));
  if (verge_weight > 0.002) {
    vec3 trampled_sward =
        mix(terrain_color, mix(u_grass_dry, u_soil_color, 0.25), 0.40) * 1.04;
    vec3 compacted_verge = mix(u_soil_color, u_grass_dry, 0.42) * 1.04;
    vec3 verge_color = mix(trampled_sward,
                           compacted_verge,
                           smoothstep(0.84, 0.97, road_verge + verge_breakup * 0.20));
    verge_color *= 0.94 + 0.10 * smoothstep(-0.25, 0.25, verge_breakup);
    terrain_color =
        mix(terrain_color, verge_color, verge_weight * k_soi_road_verge_amount);
    float yard_threshold =
        clamp(0.42 + verge_breakup * 0.55 + verge_drift * 0.25 + encroachment * 0.48,
              0.22,
              0.78);
    float yard = smoothstep(yard_threshold - 0.22, yard_threshold + 0.22, yard_ground) *
                 (1.0 - rock_mask * 0.7);
    vec3 packed_earth = mix(u_soil_color, u_grass_dry, 0.30) *
                        (0.90 + 0.14 * smoothstep(-0.25, 0.25, talus_breakup));
    terrain_color = mix(terrain_color, packed_earth, yard * k_soi_yard_amount);
    if (town_ground > 0.002) {

      float town_edge = smoothstep(
          0.10 + verge_breakup * 0.30, 0.55 + verge_breakup * 0.30, town_ground);
      vec3 beaten_earth = mix(u_soil_color, k_soi_town_earth, 0.70) *
                          (0.92 + 0.13 * smoothstep(-0.30, 0.30, talus_breakup));
      beaten_earth = mix(beaten_earth,
                         beaten_earth * vec3(0.80, 0.78, 0.76),
                         smoothstep(0.18, 0.46, verge_drift) * 0.55);

      // Where the houses crowd together the ground is paved. Dust and trodden
      // earth lie over the stones in drifts, so a quarter is never one sheet.
      float paved = smoothstep(0.40, 0.74, town_ground + verge_breakup * 0.30);
      float drift = smoothstep(0.04, 0.38, verge_drift * 0.85 + talus_breakup * 0.55);
      float paving = paved * (1.0 - drift * 0.72);
      vec3 stone_base =
          mix(soi_quarried(mix(k_soi_paving_stone, k_soi_paving_stone_dry, biome_dry)),
              u_soil_color,
              0.16);
      vec3 town_color = beaten_earth;
#if SOI_SURFACE_DETAIL
      float grit_fade = band_limit(coord_footprint, 9.0);
      if (grit_fade > k_soi_band_epsilon) {
        // Pebbles and the tops of buried stones keep trodden earth from
        // reading as one flat wash at walking height.
        vec2 pebble = cellular_distances(world_coord * 9.0 + vec2(31.0, -53.0));
        float pebble_mask = (1.0 - smoothstep(0.10, 0.22, pebble.x)) *
                            smoothstep(0.02, 0.30, verge_breakup + 0.18);
        town_color = mix(town_color,
                         stone_base * (0.86 + 0.30 * fract(pebble.y * 5.7)),
                         pebble_mask * grit_fade * 0.55);
      }
#endif
      if (paving > 0.004) {
        float stone_mask = 0.84;
        float stone_tone = 1.0;
        vec3 mineral = vec3(1.0);
#if SOI_SURFACE_DETAIL
        vec2 paving_warp = vec2(verge_breakup, talus_breakup) * 0.55;
        vec2 paving_coord = world_coord * k_soi_paving_frequency + paving_warp;
        float paving_footprint = coord_footprint * k_soi_paving_frequency;
        float resolved = 1.0 - smoothstep(0.28, 0.85, paving_footprint);
        if (resolved > 0.002) {
          vec4 stone = soi_paving_cells(paving_coord);
          float joint_aa = clamp(paving_footprint * 0.75, 0.004, 0.20);
          // Dust fills the joints first, so they close before the stones go.
          float joint_width = mix(0.056, 0.025, drift);
          // Integrate across both edges of a joint so it loses contrast
          // instead of growing wider as the stones recede.
          float joint = 0.5 * (0.010 + joint_width);
          float width = joint_aa + 0.5 * (joint_width - 0.010);
          float cut = smoothstep(-width, width, stone.z - joint) +
                      smoothstep(-width, width, -stone.z - joint);
          stone_mask = mix(stone_mask, cut, resolved);
          // Edge chips, mineral tint and the bright worn crown all belong
          // to the same stone. Keep the centre smooth and the recess cool.
          float shoulder = 1.0 - smoothstep(0.02, 0.18, stone.z);
          float crown = smoothstep(0.07, 0.31, stone.z);
          float wear = (0.055 * crown - 0.095 * shoulder) * (1.0 - drift);
          // Only the exposed tops are rubbed smooth. Leave grit in the joints.
          worn_stone = crown * resolved * paving * town_edge * (1.0 - drift) *
                       (1.0 - snow_cover) * (1.0 - rock_mask);
          stone_tone += ((stone.w - 0.5) * 0.31 + wear) * resolved;
          stone_tone *= 1.0 - 0.20 * step(0.90, stone.w) * resolved;
          mineral = mix(vec3(0.91, 0.975, 1.055),
                        vec3(1.10, 1.025, 0.91),
                        mix(0.5, fract(stone.w * 7.31), resolved));
          float bevel =
              smoothstep(0.0, 0.02, stone.z) * (1.0 - smoothstep(0.03, 0.10, stone.z));
          float bevel_fade = 1.0 - smoothstep(0.035, 0.18, paving_footprint);
          paving_gradient = stone.xy * bevel * bevel_fade * paving * town_edge;
          paving_occlusion =
              1.0 - 0.10 * (1.0 - smoothstep(0.0, 0.16, stone.z)) * resolved * paving;
        }
#endif
        vec3 stone_color = stone_base * mineral * stone_tone *
                           (0.94 + 0.12 * smoothstep(-0.30, 0.30, talus_breakup));
        stone_color = mix(stone_color, beaten_earth * 1.06, 0.07 + 0.30 * drift);
        vec3 joint_color = beaten_earth * vec3(0.48, 0.51, 0.56);
        float moss =
            smoothstep(0.42, 0.84, max(u_moisture_level, environment_wetness())) *
            smoothstep(-0.15, 0.25, sward_drift + tuft * 0.55) * (1.0 - drift);
        joint_color = mix(joint_color, u_grass_primary * 0.46, 0.64 * moss);
        town_color = mix(town_color, mix(joint_color, stone_color, stone_mask), paving);
      }
      terrain_color =
          mix(terrain_color,
              town_color,
              town_edge * (1.0 - rock_mask * 0.7) * k_soi_town_ground_amount);
    }
  }
  if (wall_foot > 0.002) {
    vec3 wet_foot = mix(u_soil_color, u_rock_low, 0.35) * 0.60;
    float foot_weight = wall_foot *
                        (0.70 + 0.30 * smoothstep(-0.20, 0.20, talus_breakup)) *
                        (1.0 - 0.50 * clamp(u_snow_coverage, 0.0, 1.0));
    terrain_color = mix(terrain_color, wet_foot, foot_weight * k_soi_wall_foot_amount);
  }
  vec3 sunward_landform_tint = vec3(1.055, 1.018, 0.950);
  vec3 leeward_landform_tint = vec3(0.900, 0.965, 1.045);
  float hill_sun_tint = hill_shoulder * sunward_aspect * 0.14;
  float hill_shade_tint = hill_shoulder * leeward_aspect * 0.12;
  terrain_color *= mix(vec3(1.0), sunward_landform_tint, hill_sun_tint);
  terrain_color *= mix(vec3(1.0), leeward_landform_tint, hill_shade_tint);
  terrain_color *= 1.0 + hill_crown * 0.035 + mountain_crest * 0.050;
  vec3 sun_flat = normalize(
      vec3(environment_primary_direction().x, 0.0, environment_primary_direction().z) +
      vec3(1e-4));
  float shade_slope =
      clamp(dot(normal, -sun_flat), 0.0, 1.0) * smoothstep(0.03, 0.22, slope);
  terrain_color =
      mix(terrain_color,
          terrain_color * k_soi_terrain_shade_moss,
          shade_slope * k_soi_terrain_shade_amount * (1.0 - rock_mask * 0.5));

  terrain_color = biome_surface_saturation(terrain_color, u_grass_saturation, tactical);
  terrain_color = ground_vegetation_chroma(terrain_color);

  float wet_surface =
      damp_patch * soil_mix * max(u_moisture_level, environment_wetness());
  terrain_color *= 1.0 - u_moisture_level * 0.06 * (1.0 - rock_mask);
  terrain_color *= 1.0 - wet_surface * 0.15;
  terrain_color *= u_tint;

  GroundPaint paint = GroundPaint(vec3(0.0), 0.0, 1.0);
#if SOI_SURFACE_DETAIL
  float trodden = max(max(soil_mix, worn_ground * 0.8),
                      max(bare_patch_edge * 0.8, verge_weight * 0.75));
  trodden =
      max(max(trodden, max(yard_ground, wall_foot)),
          max(smoothstep(0.0, 0.3, town_ground), smoothstep(0.2, 0.7, tilled_ground)));
  float paved_calm = 1.0 - 0.55 * smoothstep(0.40, 0.74, town_ground);
  paved_calm *= 1.0 - 0.65 * worn_stone;
  paint = ground_paint(place,
                       clumps,
                       projection_weights,
                       trodden,
                       rock_mask,
                       smoothstep(0.25, 0.70, snow_cover),
                       paved_calm);
  terrain_color *= max(1.0 + paint.tone, 0.0);
  if (HAS_MICRODETAIL && flower_amount > 0.02) {
    vec4 flower =
        meadow_flowers(v_world_pos.xz, coord_footprint * tile_scale, flower_amount);
    terrain_color = mix(terrain_color, flower.rgb * u_tint, flower.a);
  }
#endif

  vec3 L = environment_primary_direction();

  vec3 top_relief = relief_field(top_projection);
  vec2 relief_gradient = top_relief.xy;
  vec3 relief_side_offset = vec3(0.0);
  float relief_resolved = top_relief.z * projection_weights.y;
  if (projection_weights.x > 0.0) {
    vec3 side_relief = relief_field(side_x_projection);
    relief_side_offset +=
        vec3(0.0, side_relief.y, side_relief.x) * projection_weights.x;
    relief_resolved += side_relief.z * projection_weights.x;
  }
  if (projection_weights.z > 0.0) {
    vec3 side_relief = relief_field(side_z_projection);
    relief_side_offset +=
        vec3(side_relief.x, side_relief.y, 0.0) * projection_weights.z;
    relief_resolved += side_relief.z * projection_weights.z;
  }
  float relief_lost = clamp(1.0 - relief_resolved / 0.61, 0.0, 1.0);

  const float k_rill_step = 0.05;
#if SOI_SURFACE_DETAIL
  if (HAS_MICRODETAIL) {
    relief_gradient +=
        flow_across * rill_gradient_raw.x * rill_strength * (1.0 - wall_blend) * 0.42;
  } else if (rills_resolve) {
    float rill_shifted = gradient_fbm_with_footprint(
        (rill_coord + vec2(k_rill_step, 0.0)) * k_rill_frequency + vec2(9.0, -31.0),
        rill_footprint);
    vec2 rill_gradient = flow_across * ((rill_shifted - rill_field) / k_rill_step);
    relief_gradient += rill_gradient * rill_strength * (1.0 - wall_blend) * 0.42;
  }
#endif

  float material_roughness =
      clamp(0.30 + u_soil_roughness * 0.48 + rock_mask * 0.18 - wet_surface * 0.30 -
                0.16 * worn_stone,
            0.18,
            0.96);
  float relief_amp = 0.055 + (0.055 + 0.060 * u_soil_roughness) * soil_mix +
                     0.07 * rock_mask + 0.025 * exposed_ground + 0.040 * bare_patch +
                     0.050 * talus_weight;
  relief_amp *= mix(1.0, 0.75, tactical);
  relief_amp *= k_soi_terrain_relief_damping * (1.0 - 0.60 * worn_stone);
  relief_amp *= 1.0 - snow_cover * 0.70;
  vec3 relief_offset =
      vec3(relief_gradient.x, 0.0, relief_gradient.y) * projection_weights.y +
      relief_side_offset;
  vec3 relief = -relief_offset * relief_amp +
                facet_relief * k_soi_facet_relief * rock_mask * (1.0 - snow_cover) -
                vec3(paving_gradient.x, 0.0, paving_gradient.y) * k_soi_paving_relief *
                    (1.0 - snow_cover) -
                vec3(farm_gradient.x, 0.0, farm_gradient.y) * k_soi_farm_relief *
                    (1.0 - snow_cover) -
                vec3(snow_drift_gradient.x, 0.0, snow_drift_gradient.y) *
                    k_soi_snow_drift_relief -
                paint.lean * k_soi_paint_relief;
  // Only tilt the surface in its tangent plane. A steep slope must never
  // cancel the base normal or flip the light onto its underside.
  relief -= normal * dot(normal, relief);
  vec3 detail_normal = normalize(normal + relief);

  float ndl = soi_wrapped_diffuse(detail_normal);
  float concavity =
      max(gully_mask * gully_response, smoothstep(-0.025, 0.01, -curvature) * 0.35);
  float ambient_occlusion = mix(1.0, 0.74, concavity * (1.0 - 0.55 * entry_mask));

  ambient_occlusion *= 1.0 - relief_lost * relief_amp * 0.30;
  ambient_occlusion *= paving_occlusion * farm_occlusion * paint.cavity;
  ambient_occlusion *= 1.0 - 0.10 * smoothstep(0.20, 0.75, slope);
  ambient_occlusion *=
      mix(1.0, max(sheltered_ground, 0.38), 0.60 * (1.0 - 0.45 * entry_mask));

  float sun_ground_span = length(L.xz);
  vec2 sun_ground_dir = (sun_ground_span > 1e-4) ? L.xz / sun_ground_span : vec2(0.0);
  float sun_tangent = max(L.y, 0.02) / max(sun_ground_span, 1e-3);
  float micro_rise = dot(relief_gradient, sun_ground_dir) * relief_amp;
  float micro_shadow = smoothstep(sun_tangent * 0.55, sun_tangent * 1.70, micro_rise) *
                       sun_ground_span * (1.0 - relief_lost);
  float direct_occlusion = 1.0 - micro_shadow * (0.26 + 0.20 * soil_mix);

  vec3 sun_light = environment_primary_color() * environment_primary_intensity();
  vec3 ambient_term = ambient_occlusion * environment_ambient_light(detail_normal);
  float steep_fill = smoothstep(0.30, 0.72, slope) * rock_mask;
  ambient_term +=
      environment_sky_color() * environment_ambient_intensity() * steep_fill * 0.38;

  float wet_glint =
      wet_surface *
      soi_wet_highlight(
          detail_normal, view_dir, L, mix(0.45, 0.65, material_roughness), 0.025) *
      0.48;

  float grazing = pow(1.0 - clamp(dot(detail_normal, view_dir), 0.0, 1.0), 5.0);
  float sheen = grazing * (0.020 + 0.070 * u_moisture_level) *
                (1.0 - material_roughness) * (1.0 - rock_mask * 0.55);

  float shrine_corruption = sample_shrine_corruption(v_world_pos.xz);
  float blight_vein = 0.0;
  if (shrine_corruption > 0.004) {
    float blight = clamp(shrine_corruption * (0.85 + 0.30 * worn_breakup), 0.0, 1.0);
    float fissure =
        smoothstep(0.56, 0.86, verge_breakup) * smoothstep(0.25, 0.85, blight);
    terrain_color = blighted_ground(terrain_color, blight, fissure);
    wet_glint *= (1.0 - 0.78 * blight);
    sheen *= (1.0 - 0.88 * blight);

    // Cracks along a noise contour, breathing slowly. They are what still shows
    // of the blight once night has taken the ash around them.
    float crack_field = noise21(v_world_pos.xz * 0.62) * 0.74 +
                        noise21(v_world_pos.xz * 1.9 + vec2(11.0, -7.0)) * 0.26;
    float crack = 1.0 - smoothstep(0.002, 0.017, abs(crack_field - 0.5));
    crack *= smoothstep(0.34, 0.72, noise21(v_world_pos.xz * 0.19 + vec2(-23.0, 5.0)));
    float breath = 0.78 + 0.22 * sin(environment_cloud_time() * 1.3 +
                                     noise21(v_world_pos.xz * 0.21) * 9.0);
    blight_vein = crack * smoothstep(0.30, 0.90, blight) * breath;
  }

  vec3 lit_color =
      terrain_color *
      (ambient_term + sun_light * (ndl * direct_occlusion * 0.76 + wet_glint) + sheen) *
      u_ambient_boost * environment_exposure();
  float shadow = directional_shadow_amount(v_world_pos, normal);
  float direct_share = mix(k_soi_unlit_shadow_share, 1.0, smoothstep(0.03, 0.42, ndl));
  lit_color =
      mix(lit_color, lit_color * environment_shadow_tint(), shadow * direct_share);
  float landform_fill = smoothstep(0.12, 0.62, slope) *
                        clamp(hill_surface * 0.72 + mountain_surface, 0.0, 1.0);
  vec3 landform_fill_color = mix(environment_ground_bounce_color(),
                                 environment_sky_color(),
                                 0.66 + 0.18 * leeward_aspect);
  float landform_fill_luma = dot(landform_fill_color, vec3(0.299, 0.587, 0.114));
  landform_fill_color = mix(vec3(landform_fill_luma), landform_fill_color, 0.62);
  lit_color += terrain_color * landform_fill_color * environment_ambient_intensity() *
               environment_exposure() * landform_fill * (0.90 + 0.46 * leeward_aspect);
  float landform_rim = smoothstep(0.16, 0.62, slope) *
                       clamp(hill_surface * 0.55 + mountain_surface, 0.0, 1.0);
  lit_color += terrain_color * soi_rim_light(detail_normal, view_dir) * landform_rim *
               mix(0.28, 0.48, rock_mask);
  vec3 open_ground_light = ground_open_light();
  vec3 open_ground_lit =
      terrain_color * open_ground_light * u_ambient_boost * environment_exposure();
  lit_color =
      ground_shade_grade(lit_color,
                         open_ground_lit,
                         mix(k_ground_shade_tone, k_soi_snow_shade_tone, snow_cover));
#if SOI_SURFACE_DETAIL
  if (snow_cover > 0.05) {

    float sparkle_fade =
        (1.0 - smoothstep(0.12, 0.50, coord_footprint * 30.0)) * (1.0 - shadow);
    if (sparkle_fade > k_soi_band_epsilon) {
      vec2 crystal = floor(world_coord * 30.0);
      vec2 in_crystal = fract(world_coord * 30.0) - 0.5;
      sparkle_fade *= 1.0 - smoothstep(0.10, 0.34, length(in_crystal));
      float chance = fract(sin(dot(crystal, vec2(127.1, 311.7))) * 43758.5453);
      vec3 facet = normalize(detail_normal +
                             (vec3(fract(chance * 37.0), 0.0, fract(chance * 91.0)) -
                              vec3(0.5, 0.0, 0.5)) *
                                 0.9);
      float glint = pow(max(dot(reflect(-L, facet), view_dir), 0.0), 24.0);
      lit_color += sun_light * smoothstep(0.94, 0.97, chance) * glint *
                   k_soi_snow_sparkle * snow_cover * sparkle_fade *
                   smoothstep(0.03, 0.42, dot(detail_normal, L)) *
                   environment_exposure();
    }
  }
#endif
  lit_color *= ground_daylight_gain(open_ground_light, lit_color, open_ground_lit);
  lit_color += terrain_color * local_lighting(v_world_pos, detail_normal);
  float lamp_ground =
      soi_lamp_ground(ground_ecology) * soi_unblighted(shrine_corruption);
  if (lamp_ground > 0.01) {
    lit_color += terrain_color *
                 soi_lamplight(v_world_pos, detail_normal, v_world_pos.y) *
                 (lamp_ground * k_lamp_ground_gain);
  }
  lit_color += blight_glow(blight_vein);
  // Land nobody has scouted is the same land, greyed out. Only what the enemy does on
  // it is a secret, and that is not the ground's to tell.
  if (visibility_mask_active()) {
    lit_color = scouted > 0.0 ? mix(unscouted_color,
                                    scouted_surface_color(lit_color, visibility),
                                    scouted)
                              : unscouted_color;
  }

  if (u_horizon_dressing > 0.5) {
    // Broad folds carry the sun and sky across the distant ridges. Keep
    // the foreground stone pattern on the foothills where it reads to scale.
    float distance_fade = smoothstep(25.0, 170.0, view_distance);
    float ridge = (1.0 - v_feature_foot) * smoothstep(0.7, 5.0, v_world_pos.y);
    vec2 folds = v_world_pos.xz * 0.18 + v_world_pos.y * vec2(-0.02, 0.06);
    float ridge_light = dot(normal, L);
    float gully = soi_fbm_23e5ab(folds) - 0.47;
    float sunward = smoothstep(0.02, 0.74, ridge_light + 0.85 * gully);
    vec3 rock = mix(u_rock_low, u_rock_high, 0.5 + gully * 0.85);
    vec3 daylight =
        environment_sky_color() * vec3(0.32, 0.39, 0.46) + sun_light * sunward * 0.52;
    vec3 slope_color = rock * daylight * environment_exposure();
    lit_color = mix(lit_color, slope_color, ridge * 0.88 * (1.0 - snow_cover));
    float aerial = (1.0 - v_feature_foot) * (0.18 + 0.48 * distance_fade) *
                   (1.0 - 0.55 * environment_night_amount());
    vec3 haze = environment_horizon_haze() * environment_exposure();
    vec3 distance_tone = mix(haze, haze * vec3(0.54, 0.71, 0.87), ridge);
    lit_color = mix(lit_color, distance_tone, aerial);
  }

#endif
  frag_color = vec4(lit_color, 1.0);
}
