#version 330 core
#include "biome_palette.glsl"
#include "directional_shadows.glsl"
#include "environment_lighting.glsl"
#include "ground_shade.glsl"
#include "local_lighting.glsl"
#include "noise.glsl"
#include "surface_detail.glsl"
#include "visibility_mask.glsl"

out vec4 frag_color;

in vec2 tex_coord;
in vec3 world_pos;
in vec3 v_normal;

uniform float time;

uniform float u_segment_visibility;
uniform int u_water_surface_kind;
uniform int u_ground_type;

uniform vec3 u_ground_color;
uniform vec3 u_grass_secondary;
uniform vec3 u_grass_dry;
uniform vec3 u_soil_color;
uniform vec3 u_rock_low;
uniform vec3 u_rock_high;
uniform vec3 u_snow_color;
uniform float u_moisture_level;
uniform float u_rock_exposure;
uniform float u_snow_coverage;
uniform float u_ambient_boost;
uniform vec3 u_camera_pos;

const float k_wet_band_reach = 0.40;
const float k_wet_band_darkening = 0.21;
const vec3 k_wet_band_tint = vec3(0.94, 0.97, 1.02);

float saturate(float value) {
  return clamp(value, 0.0, 1.0);
}

vec3 saturate(vec3 value) {
  return clamp(value, vec3(0.0), vec3(1.0));
}

float fbm(vec2 point) {
  float result = 0.0;
  float amplitude = 0.52;

  const mat2 octave_rotation = mat2(0.80, -0.60, 0.60, 0.80);

  for (int octave = 0; octave < SOI_TERRAIN_NOISE_OCTAVES; ++octave) {
    result += soi_value_noise_e2c097(point) * amplitude;

    point = octave_rotation * point * 2.03 + vec2(7.1, -3.8);

    amplitude *= 0.48;
  }

  return result;
}

float band_limit(float texels_per_pixel, float frequency) {
  return 1.0 - smoothstep(0.30, 0.85, texels_per_pixel * frequency);
}

// Keep each pebble's colour, contact shadow and slope together. At a
// boundary between stones, taper both slopes into the gap.
struct BankPebble {
  float cover;
  float tint;
  vec2 slope;
};

BankPebble bank_pebble(vec2 point, float pixel) {
  vec2 cell = floor(point);
  vec2 local = fract(point);
  float nearest = 8.0;
  float second = 8.0;
  vec2 slope = vec2(0.0);
  float tint = 0.0;
  for (int y = -1; y <= 1; ++y) {
    for (int x = -1; x <= 1; ++x) {
      vec2 offset = vec2(float(x), float(y));
      vec2 seed = vec2(soi_hash21_d64971(cell + offset),
                       soi_hash21_d64971(cell + offset + 19.7));
      vec2 delta = local - (offset + 0.14 + 0.72 * seed);
      float distance_sq = dot(delta, delta);
      if (distance_sq < nearest) {
        second = nearest;
        slope = delta;
        tint = fract(seed.x * 5.7 + seed.y * 3.1);
        nearest = distance_sq;
      } else {
        second = min(second, distance_sq);
      }
    }
  }
  float radius = 0.16 + tint * 0.21;
  float edge = 0.045 + pixel * 0.5;
  float cover = 1.0 - smoothstep(radius - edge, radius + edge, sqrt(nearest));
  cover *= smoothstep(0.0, edge, second - nearest) * band_limit(pixel, 1.0);
  return BankPebble(cover, tint, slope / radius);
}

vec3 safe_normalize(vec3 value, vec3 fallback) {
  float length_squared = dot(value, value);

  if (length_squared <= 0.000001) {
    return fallback;
  }

  return value * inversesqrt(length_squared);
}

vec3 procedural_detail_normal(vec3 base_normal, vec2 point, float strength) {
  const float sample_step = 0.08;

  float center = fbm(point);

  float dx = fbm(point + vec2(sample_step, 0.0)) - center;

  float dz = fbm(point + vec2(0.0, sample_step)) - center;

  vec3 detail_offset = vec3(-dx, 0.0, -dz) * strength;

  return safe_normalize(base_normal + detail_offset, base_normal);
}

float calculate_visibility() {
  if (!visibility_mask_active()) {
    return 1.0;
  }

  vec2 visibility_uv =
      visibility_mask_uv(world_pos.xz, u_visibility_size, u_visibility_tile_size);
  if (visibility_uv.x < 0.0 || visibility_uv.y < 0.0 || visibility_uv.x > 1.0 ||
      visibility_uv.y > 1.0) {
    return -1.0;
  }

  VisibilityMask mask = sample_visibility_mask(
      u_visibility_tex, world_pos.xz, u_visibility_size, u_visibility_tile_size);

  float memory = saturate(u_explored_alpha) * visibility_memory_falloff(mask);
  return mix(memory, 1.0, visibility_live_weight(mask));
}

void main() {

  float river = u_water_surface_kind == 0 ? 1.0 : 0.0;
  float biome_forest = float(u_ground_type == k_forest_mud);
  float biome_dry = float(u_ground_type == k_grass_dry);
  float biome_rocky = float(u_ground_type == k_soil_rocky);
  float biome_alpine = float(u_ground_type == k_alpine_mix);
  float biome_fertile = float(u_ground_type == k_soil_fertile);

  float wash_speed = mix(0.018, 0.052, river);
  vec2 world_uv = world_pos.xz * 0.22;
  vec2 slow_wash = vec2(time * wash_speed, -time * wash_speed * 0.35);

  float macro = fbm(world_uv * 0.42 + vec2(11.0, -7.0));
  float detail = fbm(world_uv * 1.65 + vec2(-3.0, 17.0));
  float grain = soi_value_noise_e2c097(world_uv * 8.5 + vec2(29.0));
  float deposit_field = fbm(world_uv * 0.78 + vec2(-24.0, 31.0));
  float edge_macro = fbm(world_uv * 0.48 + vec2(37.0, -11.0));
  float edge_detail = fbm(world_uv * 2.15 + slow_wash + vec2(-9.0, 24.0));

  float edge_shift = (edge_macro - 0.5) * 0.18 + (edge_detail - 0.5) * 0.055 +
                     (deposit_field - 0.5) * 0.055;
  float shore_t = saturate(tex_coord.x + edge_shift);

  float moisture = max(saturate(u_moisture_level), environment_wetness());
  float rock_exposure = saturate(u_rock_exposure);
  float snow_coverage = saturate(u_snow_coverage);

  float mud_weight = biome_forest * 0.70 + biome_dry * 0.14 + biome_rocky * 0.12 +
                     biome_alpine * 0.07 + biome_fertile * 0.64;
  float sand_weight = biome_forest * 0.12 + biome_dry * 0.66 + biome_rocky * 0.18 +
                      biome_alpine * 0.08 + biome_fertile * 0.18;
  float stone_weight = biome_forest * 0.18 + biome_dry * 0.20 + biome_rocky * 0.70 +
                       biome_alpine * 0.85 + biome_fertile * 0.18;

  mud_weight *= 0.70 + smoothstep(0.34, 0.72, macro + moisture * 0.12) * 0.68;
  sand_weight *=
      0.68 + smoothstep(0.36, 0.72, deposit_field + (1.0 - moisture) * 0.12) * 0.66;
  stone_weight *= 0.66 + smoothstep(0.38, 0.74, detail + rock_exposure * 0.18) * 0.76;
  float sediment_weight_sum = max(mud_weight + sand_weight + stone_weight, 0.001);
  mud_weight /= sediment_weight_sum;
  sand_weight /= sediment_weight_sum;
  stone_weight /= sediment_weight_sum;

  float wetness = 1.0 - smoothstep(0.045, mix(0.28, 0.40, mud_weight), shore_t);
  wetness = max(wetness, environment_wetness() * 0.55);
  float contact = 1.0 - smoothstep(0.004, 0.070, shore_t);
  float damp_band =
      smoothstep(0.02, 0.12, shore_t) * (1.0 - smoothstep(0.34, 0.62, shore_t));

  vec3 grass_primary = max(u_ground_color, vec3(0.025));
  vec3 grass_secondary = max(u_grass_secondary, vec3(0.025));
  vec3 grass_dry = max(u_grass_dry, vec3(0.025));
  vec3 soil = max(u_soil_color, vec3(0.025));
  vec3 rock_low = max(u_rock_low, vec3(0.025));
  vec3 rock_high = max(u_rock_high, vec3(0.025));

  vec3 terrain_grass =
      mix(grass_primary, grass_secondary, smoothstep(0.24, 0.76, macro));
  float terrain_dryness = saturate((1.0 - moisture) * 0.44 + (detail - 0.42) * 0.25);
  terrain_grass = mix(terrain_grass, grass_dry, terrain_dryness);
  terrain_grass = biome_grass_color(terrain_grass, u_ground_type, terrain_dryness, 1.0);
  float terrain_soil_mask =
      smoothstep(0.58, 0.82, macro * 0.55 + detail * 0.30 + deposit_field * 0.15);
  vec3 terrain_soil = mix(soil, grass_dry, 0.12 + (1.0 - moisture) * 0.18);
  float terrain_rock_mask =
      smoothstep(0.58, 0.84, detail + rock_exposure * 0.20) *
      (rock_exposure * 0.70 + biome_rocky * 0.18 + biome_alpine * 0.24);
  vec3 terrain_rock = mix(rock_low, rock_high, detail);

  vec3 map_ground = mix(terrain_grass, terrain_soil, terrain_soil_mask * 0.48);
  map_ground = mix(map_ground, terrain_rock, terrain_rock_mask * 0.58);
  float bank_snow = smoothstep(0.52, 0.76, macro + detail * 0.14) * snow_coverage;
  map_ground = mix(map_ground, max(u_snow_color, vec3(0.025)), bank_snow * 0.84);
  vec3 map_ground_gray = vec3(dot(map_ground, vec3(0.299, 0.587, 0.114)));
  map_ground = mix(map_ground_gray, map_ground, 0.72) * vec3(1.025, 0.96, 0.985);

  vec3 mud_color = soil * mix(vec3(0.70, 0.74, 0.68), vec3(0.58, 0.66, 0.58), moisture);
  mud_color = mix(mud_color, soil * vec3(0.90, 0.88, 0.78), shore_t);
  vec3 sand_color = mix(soil, grass_dry, 0.58) *
                    mix(vec3(0.90, 0.88, 0.76), vec3(1.09, 1.04, 0.88), 1.0 - moisture);
  vec3 shingle_color = mix(rock_low, rock_high, grain * 0.58 + detail * 0.42) *
                       mix(vec3(0.74, 0.77, 0.74), vec3(0.94, 0.93, 0.88), shore_t);

  float mud_zone = smoothstep(0.40 - mud_weight * 0.12,
                              0.66 - mud_weight * 0.08,
                              macro * 0.50 + (1.0 - detail) * 0.22 + edge_macro * 0.18 +
                                  moisture * 0.10);
  float shingle_zone = smoothstep(0.45 - stone_weight * 0.16,
                                  0.70 - stone_weight * 0.10,
                                  detail * 0.42 + grain * 0.20 + deposit_field * 0.24 +
                                      rock_exposure * 0.14);
  vec3 earth = mix(sand_color, mud_color, mud_zone * (0.30 + mud_weight * 0.70));
  earth = mix(earth, shingle_color, shingle_zone * (0.26 + stone_weight * 0.74));
  earth *= 0.88 + (macro - 0.5) * 0.16 + (detail - 0.5) * 0.09 + (grain - 0.5) * 0.045;

  float vegetation_strength = biome_forest * 0.82 + biome_dry * 0.26 +
                              biome_rocky * 0.18 + biome_alpine * 0.10 + biome_fertile;
  float grass_fingers =
      fbm(world_uv * 0.92 + vec2(-31.0, 6.0)) * 0.58 + edge_macro * 0.42;
  float grass_threshold = 0.58 - vegetation_strength * 0.10 + (shore_t - 0.42) * 0.50;
  float grass_patches =
      smoothstep(grass_threshold, grass_threshold + 0.18, grass_fingers + macro * 0.18);
  float grass_cover = smoothstep(0.025, 0.48, shore_t) * grass_patches *
                      vegetation_strength * (1.0 - stone_weight * 0.55);
  vec3 grass_color = terrain_grass * mix(0.80, 0.98, detail);
  earth = mix(earth, grass_color, saturate(grass_cover));

  float exposed_bank = smoothstep(0.34,
                                  0.62,
                                  deposit_field * 0.38 + macro * 0.24 +
                                      edge_macro * 0.22 + edge_detail * 0.16);
  exposed_bank = max(exposed_bank, mud_zone * mud_weight * 0.86);
  exposed_bank = max(exposed_bank, shingle_zone * (0.34 + stone_weight * 0.66));
  exposed_bank = max(exposed_bank, stone_weight * (0.54 + detail * 0.24));
  exposed_bank = max(exposed_bank, sand_weight * deposit_field * 0.72);
  earth = mix(map_ground, earth, 0.18 + exposed_bank * 0.82);

  float land_merge = smoothstep(
      0.38 + (edge_macro - 0.5) * 0.14, 0.88 + (deposit_field - 0.5) * 0.10, shore_t);
  earth = mix(earth, map_ground * mix(0.91, 1.01, detail), land_merge);

  float footprint = max(length(fwidth(world_uv)), 1e-5);
  vec2 bed = world_uv + vec2(grain, detail) * 0.024;
  BankPebble cobble =
      bank_pebble(bed * vec2(9.8, 7.6) + vec2(41.0, -13.0), footprint * 9.8);
  BankPebble shingle = bank_pebble(bed * 22.0 + vec2(-19.0, 8.0), footprint * 22.0);
  float bar_field =
      smoothstep(0.37, 0.71, deposit_field * 0.44 + macro * 0.22 + detail * 0.34);
  float pebble_region =
      smoothstep(0.0, 0.08, shore_t) * (1.0 - smoothstep(0.48, 0.78, shore_t));
  float deposit =
      pebble_region * mix(0.61, 1.0, bar_field) * saturate(0.28 + 0.94 * stone_weight);
  float large = cobble.cover * deposit;
  float small = shingle.cover * deposit * (1.0 - cobble.cover);
  float pebbles = large + small;
  float stone_tint = (large * cobble.tint + small * shingle.tint) / max(pebbles, 1e-4);
  vec3 stone_color = mix(rock_low, rock_high, stone_tint * 0.74 + detail * 0.26);
  stone_color *= mix(0.86, 1.06, smoothstep(0.04, 0.50, shore_t));
  earth = mix(earth, stone_color, pebbles * 0.92);
  float edge_shadow = cobble.cover * (1.0 - cobble.cover) +
                      shingle.cover * (1.0 - shingle.cover) * (1.0 - cobble.cover);
  earth *= 1.0 - 0.84 * deposit * edge_shadow;

  float waterline =
      contact * exposed_bank * (0.42 + 0.58 * smoothstep(0.34, 0.72, detail));
  earth *= 1.0 - waterline * (0.08 + mud_weight * 0.09);
  float stain =
      smoothstep(0.045, 0.095, shore_t) * (1.0 - smoothstep(0.11, 0.22, shore_t));
  earth = mix(earth, earth * vec3(0.76, 0.82, 0.78), stain * 0.38);

  float deposited_silt_noise =
      fbm(vec2(tex_coord.y * 7.0 + macro, world_uv.y * 0.35 - slow_wash.x));
  float deposited_silt = damp_band * smoothstep(0.60, 0.84, deposited_silt_noise);
  earth *= 1.0 - deposited_silt * (0.06 + sand_weight * 0.10);

  float shore_extent = biome_forest * 0.72 + biome_dry * 0.74 + biome_rocky * 0.88 +
                       biome_alpine * 0.91 + biome_fertile * 0.78 +
                       (1.0 - river) * 0.045;
  shore_extent = max(shore_extent, 0.72);
  float transition_field =
      deposit_field * 0.40 + macro * 0.28 + edge_macro * 0.22 + detail * 0.10;
  float transition_coverage =
      smoothstep(0.36 + shore_t * 0.09, 0.57 + shore_t * 0.11, transition_field);

  vec3 base_normal = safe_normalize(v_normal, vec3(0.0, 1.0, 0.0));

  float relief_fade = band_limit(footprint, 2.8);
  float relief_strength = 0.36 * (0.35 + grain) * relief_fade;
  vec3 normal = procedural_detail_normal(base_normal, world_uv * 2.8, relief_strength);

  // Tilt the light-facing sides of rounded stones using the same sites
  // and coverage as their albedo so the relief fades with the shingle.
  vec2 relief = large * cobble.slope + small * shingle.slope;
  normal = safe_normalize(normal + vec3(relief.x, 0.0, relief.y) * 0.85, base_normal);

  vec3 film_normal = normal;

#if SOI_SURFACE_DETAIL
  SoiPlace place = soi_place(world_pos);
  SoiSurface gravel = soi_lay_surface(place, normal, k_surface_earth, 3.1, 0.50);
  SoiSurface turf = soi_lay_surface(place, normal, k_surface_turf, 2.6, 0.40);
  SoiSurface surface =
      soi_blend_surface(gravel, turf, saturate(land_merge * grass_cover));
  // Damp silt and polished pebbles carry less of the painted fine grain.
  float grain_strength = (1.0 - 0.65 * pebbles) * (1.0 - 0.34 * wetness);
  normal = safe_normalize(mix(normal, surface.normal, grain_strength), normal);
  earth *= mix(1.0, surface.tone, grain_strength * 0.68);
#endif

  vec3 light_dir = environment_primary_direction();

  vec3 view_dir = safe_normalize(u_camera_pos - world_pos, normal);

  float ambient_occlusion = mix(0.82, 1.0, smoothstep(0.0, 0.38, shore_t));
  ambient_occlusion *= 1.0 - (1.0 - relief_fade) * pebbles * 0.30;

  vec3 ambient_term = ambient_occlusion * environment_ambient_light(normal);

  float exposure =
      environment_exposure() * (u_ambient_boost > 0.001 ? u_ambient_boost : 1.0);
  vec3 color = earth * (ambient_term + soi_key_light(normal) * 0.70) * exposure;

  // A thin film fills the fine grain. Its reflection follows the rounded
  // stones with only a trace of the much finer painted normal.
  vec3 wet_normal = safe_normalize(mix(film_normal, normal, 0.18), base_normal);
  float roughness = mix(0.44, 0.64, max(shore_t, 1.0 - relief_fade));
  float wet_specular =
      soi_wet_highlight(wet_normal, view_dir, light_dir, roughness, 0.035);
  color += environment_primary_color() * environment_primary_intensity() * exposure *
           wet_specular * wetness * (0.24 + contact * 0.16);

  vec3 contact_color = color * vec3(0.68, 0.73, 0.70);

  color = mix(color, contact_color, contact * 0.16);
  float wet_reach = k_wet_band_reach * (0.40 + 1.35 * edge_macro) *
                    (0.80 + 0.40 * max(moisture, environment_wetness()));
  float wet_soil = 1.0 - smoothstep(0.03, max(wet_reach, 0.08), shore_t);
  wet_soil *= 0.45 + 0.55 * smoothstep(0.30, 0.70, deposit_field);
  color *= mix(vec3(1.0), k_wet_band_tint * (1.0 - k_wet_band_darkening), wet_soil);

  float segment_visibility = saturate(u_segment_visibility);

  float visibility_factor = calculate_visibility();
  if (visibility_factor < 0.0) {
    discard;
  }
  color *= visibility_factor * segment_visibility;
  if (visibility_mask_active()) {

    float unseen_blend = visibility_unseen_blend(visibility_mask_fetch(world_pos.xz));
    color = mix(unseen_surface_color(color), color, unseen_blend);
  }

  float core_alpha =
      (1.0 - smoothstep(0.10 + mud_weight * 0.03, 0.30 + mud_weight * 0.06, shore_t)) *
      mix(0.70, 1.0, smoothstep(0.40, 0.67, exposed_bank + transition_coverage * 0.12));
  float transition_envelope = 1.0 - smoothstep(0.12, shore_extent, shore_t);
  float broken_transition =
      transition_envelope * transition_coverage * (0.30 + exposed_bank * 0.70);
  float pebble_islands = (1.0 - smoothstep(0.26, shore_extent + 0.04, shore_t)) *
                         pebbles * (0.38 + stone_weight * 0.52);
  float grass_islands =
      (1.0 - smoothstep(0.30, shore_extent, shore_t)) * grass_cover * 0.72;
  float edge_fade = saturate(
      max(core_alpha, max(broken_transition, max(pebble_islands, grass_islands))));

  color = apply_directional_shadow(color, world_pos, base_normal);
  color *= ground_daylight_gain(ground_open_light());
  color += color * local_lighting(world_pos, base_normal);
  frag_color = vec4(color, segment_visibility * edge_fade);
}
