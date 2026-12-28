#version 330 core
#include "directional_shadows.glsl"
#include "environment_lighting.glsl"
#include "foliage_bump.glsl"
#include "frame_data.glsl"
#include "lens_line.glsl"
#include "local_lighting.glsl"
#include "noise.glsl"
#include "surface_detail.glsl"
#include "visibility_mask.glsl"

in vec3 v_normal;
in vec3 v_world_pos;
in vec3 v_color;
in vec2 v_tex_coord;
in float v_foliage_mask;
in float v_needle_seed;
in float v_bark_seed;
in vec3 v_local_pos;
in float v_bough;
in float v_corruption;
flat in float v_lens_inside;

uniform vec3 u_camera_pos;
uniform float u_snow_coverage;

out vec4 frag_color;

const float k_needle_scatter = 0.56;
const float k_trunk_base_cut = 0.028;

#ifdef SOI_CYPRESS
const vec3 k_needle_grain = vec3(36.0, 9.0, 36.0);
const vec3 k_needle_clump = vec3(15.0, 5.5, 15.0);
const vec3 k_needle_deep = vec3(0.045, 0.086, 0.069);
const vec3 k_needle_mid = vec3(0.092, 0.182, 0.114);
const vec3 k_needle_light = vec3(0.204, 0.320, 0.167);
const vec3 k_needle_sun = vec3(0.316, 0.417, 0.181);
const float k_spray_tile = 0.26;
#else
const vec3 k_needle_grain = vec3(30.0, 13.0, 30.0);
const vec3 k_needle_clump = vec3(11.0);
const vec3 k_needle_deep = vec3(0.067, 0.122, 0.087);
const vec3 k_needle_mid = vec3(0.132, 0.231, 0.146);
const vec3 k_needle_light = vec3(0.219, 0.370, 0.205);
const vec3 k_needle_sun = vec3(0.357, 0.466, 0.205);
const float k_spray_tile = 0.30;
#endif

const float PI = 3.14159265359;
const float TWO_PI = 6.28318530718;

void main() {
  vec3 needle_seed_offset =
      vec3(v_needle_seed * 41.0, v_needle_seed * 17.0, v_needle_seed * 63.0);
  if (v_corruption > 0.10 && v_foliage_mask > 0.44 && length(v_local_pos.xz) > 0.055) {
    float strip_noise = soi_noise3(v_local_pos * 7.5 + needle_seed_offset);
    if (strip_noise < v_corruption * 0.80) {
      discard;
    }
  }
  if (soi_depth_only_pass()) {
    if (v_tex_coord.y < k_trunk_base_cut)
      discard;
    return;
  }
  if (soi_lens_hides(v_world_pos) || soi_dithered_away(1.0 - v_lens_inside)) {
    discard;
  }

  vec3 geometric_normal = normalize(v_normal);
  vec3 l = environment_primary_direction();
  vec3 view_dir = normalize(u_camera_pos - v_world_pos);

  vec3 pixel_span = fwidth(v_local_pos);
  float footprint = max(max(pixel_span.x, pixel_span.z), pixel_span.y);
  float fine_detail = 1.0 - smoothstep(0.006, 0.026, footprint);
  float mid_detail = 1.0 - smoothstep(0.016, 0.055, footprint);

  float needle_fine = soi_noise3(v_local_pos * k_needle_grain + needle_seed_offset);
  float needle_clump =
      soi_noise3(v_local_pos * k_needle_clump + needle_seed_offset.zxy);
  float needle_tuft = soi_noise3(v_local_pos * 4.6 + needle_seed_offset.yzx);
  // Differentiate the original signal, never a value containing fwidth.
  float bump_height = needle_clump + needle_tuft * 0.55;
  needle_tuft = mix(0.5, needle_tuft, 1.0 - smoothstep(0.05, 0.16, footprint));
  needle_fine = mix(0.5, needle_fine, fine_detail);
  needle_clump = mix(0.5, needle_clump, mid_detail);

  vec3 needle_deep = k_needle_deep;
  vec3 needle_mid = k_needle_mid;
  vec3 needle_light = k_needle_light;
  vec3 needle_sun = k_needle_sun;

  float grain =
      clamp(needle_clump * 0.80 + (needle_fine - 0.5) * 0.20 + 0.10, 0.0, 1.0);
  vec3 needle_color = mix(needle_deep, needle_mid, grain);
  needle_color =
      mix(needle_color, needle_light, smoothstep(0.48, 0.92, needle_tuft) * 0.45);

  needle_color = mix(needle_color, v_color, 0.23);
  needle_color *= mix(vec3(0.87, 0.98, 1.10), vec3(1.13, 1.01, 0.86), v_needle_seed);

  vec3 n = perturb_normal(
      geometric_normal, v_world_pos, bump_height, 0.20 * v_foliage_mask * mid_detail);

#if SOI_SURFACE_DETAIL
  bool leafy = v_foliage_mask > 0.5;
  SoiSurface surface = soi_clothe_surface(soi_place(v_world_pos),
                                          soi_place(v_local_pos),
                                          n,
                                          leafy ? k_surface_leaves : k_surface_bark,
                                          leafy ? k_spray_tile : 0.34,
                                          leafy ? 0.80 : 1.10);
  n = surface.normal;
  needle_color *= mix(1.0, surface.tone, 0.70);
#else
  SoiSurface surface = soi_plain_surface(n);
#endif

  vec3 shading_normal =
      normalize(mix(n, n + vec3(0.0, 1.2, 0.0), v_foliage_mask * 0.50));

  float ndl = dot(shading_normal, l);
  float wrap = clamp((ndl + 0.26) / 1.26, 0.0, 1.0);
  wrap *= wrap * (3.0 - 2.0 * wrap);
  float backlight = max(-dot(n, l), 0.0);

  vec3 sun = environment_primary_color() * environment_primary_intensity();
  vec3 sky = environment_sky_color();
  vec3 illumination =
      environment_ambient_light(geometric_normal) * mix(1.0, 1.06, v_foliage_mask) +
      soi_key_light(geometric_normal) * mix(0.72, 1.0, v_foliage_mask) +
      soi_canopy_scatter(geometric_normal) * v_foliage_mask * k_needle_scatter;

  float sun_catch = smoothstep(0.45, 1.00, wrap) * mix(0.20, 0.62, needle_clump);
  needle_color = mix(needle_color, needle_sun, sun_catch * v_foliage_mask);

  float underside = 1.0 - smoothstep(-0.30, 0.10, geometric_normal.y);
  float radius = length(v_local_pos.xz);
  float canopy_core = 1.0 - smoothstep(0.06, 0.42, radius);
  float shelf_ao = underside * (0.40 + canopy_core * 0.55);
  float bough_edge = smoothstep(0.30, 0.95, v_bough);
  float canopy_height = clamp(v_tex_coord.y, 0.0, 1.12);

  float shelf = mix(1.0, 0.70, clamp(shelf_ao, 0.0, 1.0));
  float core = mix(1.0, 0.80, canopy_core * 0.85);
  float tier = mix(0.84, 1.12, smoothstep(0.34, 1.06, canopy_height));
  float bough_lift = mix(1.0, 1.18, bough_edge);
  float hemi = clamp(geometric_normal.y * 0.5 + 0.5, 0.0, 1.0);
  float canopy_occlusion = clamp(shelf * core * tier * bough_lift, 0.36, 1.12);
  float ao = mix(1.0, canopy_occlusion, v_foliage_mask) * mix(0.72, 1.0, hemi) *
             soi_surface_cavity(surface, 0.42);

  float old_needles = (1.0 - smoothstep(0.42, 0.70, v_tex_coord.y)) *
                      smoothstep(0.72, 0.96, needle_fine);
  needle_color = mix(needle_color, vec3(0.34, 0.265, 0.145), old_needles * 0.30);

  // The ring mesh wraps U from its last vertex to zero. Follow the
  // wood in model space so the grain also crosses that seam.
  vec3 bark_coord = v_local_pos * vec3(128.0, 19.0, 128.0) + v_bark_seed * 13.0;
  float grain_span = max(max(pixel_span.x, pixel_span.z) * 128.0, pixel_span.y * 19.0);
  float bark_noise = 0.5;
  if ((v_foliage_mask < 1.0 || v_corruption > 0.02) && grain_span < 1.0) {
    bark_noise =
        mix(0.5, soi_noise3(bark_coord), 1.0 - smoothstep(0.35, 1.0, grain_span));
  }
  float bark_stripe = sin(v_tex_coord.y * 45.0 + v_bark_seed * TWO_PI) * 0.1 + 0.9;

  vec3 bark_umber = vec3(0.177, 0.119, 0.091);
  vec3 bark_red = vec3(0.337, 0.208, 0.131);
  vec3 trunk_base = mix(bark_umber, bark_red, v_bark_seed) * bark_stripe;
  vec3 trunk_color = trunk_base * (0.82 + bark_noise * 0.40) * surface.tone;
  float trunk_moss = (1.0 - smoothstep(0.02, 0.24, v_local_pos.y)) *
                     smoothstep(0.55, 0.86, bark_noise);
  trunk_color = mix(trunk_color, vec3(0.20, 0.25, 0.17), trunk_moss * 0.48);

  trunk_color *= mix(0.68, 1.0, smoothstep(0.0, 0.16, v_local_pos.y));
  trunk_color *= mix(1.0, 0.62, smoothstep(0.30, 0.58, v_local_pos.y));

  needle_color = soi_leaf_pigment(needle_color, 0.54 * v_bough + 0.46 * needle_tuft);
  vec3 base_color = mix(trunk_color, needle_color, v_foliage_mask);
  if (v_corruption > 0.02) {
    vec3 dead_wood = mix(vec3(0.15, 0.14, 0.14), vec3(0.25, 0.23, 0.22), bark_noise);
    base_color = mix(base_color, dead_wood, smoothstep(0.05, 0.78, v_corruption));
  }
  // Sparse needle tips admit more indirect skylight than the deep wood
  // around the trunk. Keep the outer boughs readable against a low sun.
  float tips = smoothstep(0.22, 0.86, v_bough) * v_foliage_mask * (1.0 - v_corruption);
  base_color = mix(base_color, needle_light, tips * (0.12 + needle_clump * 0.16));
  float snow_dust =
      clamp(u_snow_coverage, 0.0, 1.0) * v_foliage_mask * (1.0 - 0.75 * v_corruption) *
      smoothstep(0.10, 0.70, geometric_normal.y + (needle_clump - 0.5) * 0.45);
  base_color =
      mix(base_color, vec3(0.86, 0.89, 0.94), clamp(snow_dust * 0.85, 0.0, 0.80));
  vec3 dome = environment_ambient_light(vec3(0.0, 1.0, 0.0));
  illumination += dome * (0.14 * v_foliage_mask + 0.40 * tips);
  vec3 color = base_color * illumination * ao * environment_exposure();

  float translucency = backlight * (0.16 + 0.60 * bough_edge + 0.16 * canopy_height) *
                       v_foliage_mask * mix(0.46, 1.0, needle_tuft) *
                       (1.0 - 0.95 * v_corruption);
  color += needle_color * soi_leaf_transmission(translucency * (1.0 - snow_dust)) *
           sun * environment_exposure();

  vec3 half_dir = soi_specular_half(l, view_dir);
  float needle_spec =
      pow(max(dot(shading_normal, half_dir), 0.0), 20.0) * v_foliage_mask * 0.045;
  float rim = pow(1.0 - clamp(dot(geometric_normal, view_dir), 0.0, 1.0), 4.0) *
              mix(0.030, 0.047, v_foliage_mask);
  color += sun * needle_spec;
  color += sky * rim;

  if (v_tex_coord.y < k_trunk_base_cut)
    discard;

  color = apply_directional_shadow(color, v_world_pos, geometric_normal);
  color += base_color * ao * local_lighting(v_world_pos, n);
  color = apply_visibility_world_shading(color, v_world_pos.xz);
  frag_color = vec4(color, 1.0);
}
