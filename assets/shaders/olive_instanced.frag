#version 330 core
#include "directional_shadows.glsl"
#include "environment_lighting.glsl"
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
in float v_leaf_seed;
in float v_bark_seed;
in float v_leaf_tone;
in vec3 v_local_pos;
in float v_corruption;
flat in float v_lens_inside;

uniform vec3 u_camera_pos;
uniform float u_snow_coverage;

out vec4 frag_color;

const float k_trunk_base_cut = 0.035;

void main() {
  vec3 seed = vec3(v_leaf_seed * 17.0, v_bark_seed * 11.0, v_leaf_seed * 31.0);
  if (v_corruption > 0.08 && v_foliage_mask > 0.5) {
    float strip = soi_noise3(v_local_pos * 6.0 + seed);
    if (strip < v_corruption * 0.90) {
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

  // Tint entire shoots together so sunlit growth reads at orchard scale.
  // The narrow blades are folded, two-sided sheets with a pale reverse.
  bool blade = v_foliage_mask > 0.5 && v_leaf_tone >= 0.0;
  if (blade && !gl_FrontFacing) {
    geometric_normal = -geometric_normal;
  }
  float canopy_radius = length(v_local_pos.xz);
  float canopy_edge = smoothstep(0.10, 0.50, canopy_radius);
  float canopy_height = smoothstep(0.60, 1.23, v_local_pos.y);
  float shoot = clamp(v_leaf_tone, 0.0, 1.0);
  // Break up the broad, closed boughs with groups of shoots. Fade the
  // small patches out before they become subpixel noise at map distance.
  vec3 footprint = fwidth(v_local_pos);
  float span = max(max(footprint.x, footprint.y), footprint.z);
  float detail = 1.0 - smoothstep(0.012, 0.046, span);
  float leaf_clump = mix(
      0.5, soi_noise3(v_local_pos * 8.0 + seed), 1.0 - smoothstep(0.04, 0.12, span));
  float sprigs = soi_noise3(v_local_pos * vec3(22.0, 34.0, 22.0) + seed.yzx);
  float growth = shoot * 0.48 + leaf_clump * 0.52 + (sprigs - 0.5) * 0.40 * detail;
  float leaf_age = smoothstep(0.29, 0.94, growth);
  vec3 mature = mix(vec3(0.108, 0.175, 0.119), vec3(0.146, 0.208, 0.115), v_leaf_seed);
  vec3 leaf_color = mix(mature, vec3(0.303, 0.401, 0.228), leaf_age);
  leaf_color = soi_leaf_pigment(leaf_color, 0.60 * leaf_age + 0.40 * canopy_height);
  // Glancing light picks out the waxy surface between the green shoots.
  float grazing = 1.0 - min(abs(dot(geometric_normal, view_dir)), 1.0);
  leaf_color = mix(leaf_color, vec3(0.405, 0.481, 0.306), grazing * grazing * 0.32);
  leaf_color *= mix(vec3(1.0), clamp(v_color * 2.8, 0.65, 1.25), 0.18);
  vec3 reverse_color = mix(vec3(0.222, 0.298, 0.213), vec3(0.447, 0.515, 0.361), shoot);
  if (blade && !gl_FrontFacing) {
    leaf_color = reverse_color;
  }
  if (v_leaf_tone < 0.0) {
    leaf_color = vec3(0.32, 0.305, 0.145);
  }
  vec3 n = geometric_normal;
#if SOI_SURFACE_DETAIL
  bool leafy = v_foliage_mask > 0.5;
  SoiSurface surface = soi_clothe_surface(soi_place(v_world_pos),
                                          soi_place(v_local_pos),
                                          n,
                                          leafy ? k_surface_leaves : k_surface_bark,
                                          leafy ? 0.30 : 0.34,
                                          leafy ? 0.80 : 1.10);
  n = surface.normal;
#else
  SoiSurface surface = soi_plain_surface(n);
#endif
  float backlight = max(-dot(n, l), 0.0);
  vec3 shading_normal = normalize(n + vec3(0.0, 0.48 * v_foliage_mask, 0.0));
  vec3 sun = environment_primary_color() * environment_primary_intensity();
  vec3 sky = environment_sky_color();
  vec3 illumination = environment_ambient_light(shading_normal) +
                      soi_key_light(shading_normal) * mix(0.72, 0.92, v_foliage_mask) +
                      soi_canopy_scatter(shading_normal) * v_foliage_mask * 0.72;
  float ao =
      mix(1.0, 0.57 + 0.29 * canopy_height + 0.14 * canopy_edge, v_foliage_mask) *
      soi_surface_cavity(surface, 0.42);

  vec3 bark_color = vec3(0.0);
  if (v_foliage_mask < 0.5) {
    // Local coordinates carry the grain through the forks without a UV seam.
    vec3 grain_pos = v_local_pos * vec3(25.0, 5.0, 25.0);
    float knot = soi_noise3(v_local_pos * 6.0 + seed);
    grain_pos.xz += vec2(2.1, -1.4) * knot;
    float grain =
        mix(0.5, soi_noise3(grain_pos + seed), 1.0 - smoothstep(0.012, 0.04, span));
    float fiber = mix(
        0.5, soi_noise3(grain_pos * 2.8 + seed), 1.0 - smoothstep(0.006, 0.025, span));
    bark_color = mix(vec3(0.165, 0.105, 0.075),
                     vec3(0.422, 0.322, 0.208),
                     smoothstep(0.18, 0.83, grain * 0.7 + fiber * 0.3));
    bark_color =
        mix(bark_color, vec3(0.285, 0.310, 0.162), smoothstep(0.48, 0.78, knot) * 0.34);
  }

  // Weathered wood darkens at the soil line. Young leaves collect
  // skylight at the top and the outer edge of the canopy.
  float crown = 0.62 * canopy_height + 0.38 * canopy_edge;
  bark_color *= mix(0.58, 1.0, smoothstep(0.03, 0.22, v_local_pos.y));
  leaf_color *= mix(0.89, 1.22, crown);
  vec3 base_color = mix(bark_color, leaf_color, v_foliage_mask) *
                    mix(surface.tone, 1.0, v_foliage_mask * 0.24);
  if (v_corruption > 0.02) {
    float luma = dot(base_color, vec3(0.299, 0.587, 0.114));
    vec3 dead_ash_bark = mix(
        vec3(0.16, 0.15, 0.15), vec3(0.28, 0.26, 0.25), clamp(luma * 1.8, 0.0, 1.0));
    base_color = mix(base_color, dead_ash_bark, smoothstep(0.04, 0.76, v_corruption));
  }
  float snow_dust =
      clamp(u_snow_coverage, 0.0, 1.0) * v_foliage_mask * (1.0 - 0.85 * v_corruption) *
      smoothstep(0.10, 0.70, geometric_normal.y + (leaf_clump - 0.5) * 0.45);
  base_color =
      mix(base_color, vec3(0.86, 0.89, 0.94), clamp(snow_dust * 0.80, 0.0, 0.75));
  vec3 color = base_color * illumination * ao * environment_exposure();

  float translucency =
      backlight * v_foliage_mask * (0.10 + crown * 0.56) * (1.0 - 0.96 * v_corruption);
  color += leaf_color * soi_leaf_transmission(translucency * (1.0 - snow_dust)) * sun *
           environment_exposure();

  vec3 half_dir = soi_specular_half(l, view_dir);
  float leaf_spec =
      pow(max(dot(shading_normal, half_dir), 0.0), 16.0) * v_foliage_mask * 0.060;
  float rim = pow(grazing, 4.0) * mix(0.030, 0.044, v_foliage_mask);
  color += sun * leaf_spec;

  color += mix(sky, reverse_color * dot(sky, vec3(0.333)) * 1.6, v_foliage_mask) * rim;

  if (v_tex_coord.y < k_trunk_base_cut)
    discard;

  color = apply_directional_shadow(color, v_world_pos, geometric_normal);
  color += base_color * ao * local_lighting(v_world_pos, n);
  color = apply_visibility_world_shading(color, v_world_pos.xz);
  frag_color = vec4(color, 1.0);
}
