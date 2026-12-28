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
in vec3 v_tex_coord;
in vec3 v_local_pos;
in float v_frond_reach;
in vec2 v_bark_axis;
flat in float v_frond_hue;
in float v_leaf_seed;
in float v_bark_seed;
in float v_corruption;
flat in float v_lens_inside;

uniform vec3 u_camera_pos;

out vec4 frag_color;

const float TWO_PI = 6.28318530718;

void main() {
  float frond = step(0.75, v_tex_coord.z);
  float live = step(1.75, v_tex_coord.z);
  float across = clamp((v_tex_coord.z - 1.0 - live) * 2.0, 0.0, 1.0) * frond;
  if (v_corruption > 0.12 && frond > 0.5 && across > mix(1.0, 0.22, v_corruption)) {
    discard;
  }
  if (soi_depth_only_pass()) {
    return;
  }
  if (soi_lens_hides(v_world_pos) || soi_dithered_away(1.0 - v_lens_inside)) {
    discard;
  }

  vec3 geometric_normal = normalize(v_normal);
  if (!gl_FrontFacing) {
    geometric_normal = -geometric_normal;
  }
#if SOI_SURFACE_DETAIL
  SoiSurface trunk = soi_clothe_surface(soi_place(v_world_pos),
                                        soi_place(v_local_pos),
                                        geometric_normal,
                                        k_surface_bark,
                                        0.30,
                                        1.0);
  trunk = soi_blend_surface(trunk, soi_plain_surface(geometric_normal), frond);
  geometric_normal = trunk.normal;
#else
  SoiSurface trunk = soi_plain_surface(geometric_normal);
#endif
  vec3 l = environment_primary_direction();
  vec3 view_dir = normalize(u_camera_pos - v_world_pos);

  float fibre = clamp(v_tex_coord.z * 2.0, 0.0, 1.0);
  float along = v_frond_reach;

  vec3 pixel_span = fwidth(v_local_pos);
  float footprint = max(max(pixel_span.x, pixel_span.z), pixel_span.y);
  float fine_detail = 1.0 - smoothstep(0.006, 0.026, footprint);
  float mid_detail = 1.0 - smoothstep(0.016, 0.055, footprint);

  float frond_id = v_tex_coord.x + v_leaf_seed * 0.37;
  float frond_hue = v_frond_hue;
  float tree_hue = fract(v_leaf_seed * 3.71 + v_bark_seed * 1.37);

  float leaflet_phase = along * 34.0 - across * 3.2 + frond_id * 11.0;
  float leaflet = abs(fract(leaflet_phase) - 0.5) * 2.0;
  float leaflet_gap = smoothstep(0.62, 0.95, leaflet) * smoothstep(0.30, 0.75, across);
  leaflet_gap *= 1.0 - smoothstep(0.18, 0.50, fwidth(leaflet_phase));
  float midrib = (1.0 - smoothstep(0.0, 0.16, across)) * fine_detail;

  vec3 frond_dark = vec3(0.087, 0.139, 0.065);
  vec3 frond_mid = vec3(0.160, 0.278, 0.128);
  vec3 frond_light = vec3(0.256, 0.436, 0.176);
  vec3 frond_sun = vec3(0.458, 0.559, 0.215);
  vec3 frond_rib = vec3(0.453, 0.464, 0.161);

  vec3 leaf_color = mix(frond_mid, frond_light, frond_hue * 0.45 + along * 0.25);
  leaf_color = mix(leaf_color, v_color, 0.24);
  leaf_color *= mix(vec3(0.84, 0.90, 1.0), vec3(1.06, 1.0, 0.86), tree_hue);
  leaf_color = mix(leaf_color, frond_dark, leaflet_gap * 0.23);
  leaf_color = mix(leaf_color, frond_dark, (1.0 - along) * 0.35);
  leaf_color = mix(leaf_color, frond_rib, midrib * 0.45);
  leaf_color = soi_leaf_pigment(leaf_color, 0.60 * along + 0.40 * frond_hue);
  float tip_burn =
      smoothstep(0.82, 1.0, along) * smoothstep(0.55, 0.90, frond_hue) * 0.45;
  leaf_color = mix(leaf_color, vec3(0.46, 0.40, 0.20), tip_burn);

  vec2 straw_uv =
      vec2(across * 9.0 + frond_id * 13.0, along * 40.0 + v_local_pos.y * 30.0);
  vec2 straw_span = fwidth(straw_uv);
  float straw_grain = mix(0.5,
                          soi_noise2(straw_uv),
                          1.0 - smoothstep(0.35, 1.0, max(straw_span.x, straw_span.y)));
  vec3 straw_dark = vec3(0.191, 0.103, 0.042);
  vec3 straw_light = vec3(0.456, 0.274, 0.091);
  vec3 dead_color = mix(straw_dark, straw_light, straw_grain * 0.6 + along * 0.4);

  // Interpolate the ring direction across the U seam and fit exactly
  // six scars around it. Use the direction, not atan, for the footprint.
  float bark_turn = dot(v_bark_axis, v_bark_axis) > 1e-8
                        ? atan(v_bark_axis.y, v_bark_axis.x) * (6.0 / TWO_PI)
                        : 0.0;
  float scar_row = v_local_pos.y * 30.0 + v_bark_seed * 3.0;
  float scar_a = abs(fract(scar_row + bark_turn) - 0.5) * 2.0;
  float scar_b = abs(fract(scar_row - bark_turn) - 0.5) * 2.0;
  float scar_width = fwidth(scar_row) + length(fwidth(v_bark_axis)) * (6.0 / TWO_PI);
  float pattern = smoothstep(0.55, 0.92, max(scar_a, scar_b));
  float scars =
      mix(0.46, pattern, 1.0 - smoothstep(0.18, 0.52, scar_width)) * mid_detail;
  vec3 bark_coord = v_local_pos * vec3(166.0, 44.0, 166.0) + v_bark_seed * 9.0;
  float grain_span = max(max(pixel_span.x, pixel_span.z) * 166.0, pixel_span.y * 44.0);
  float bark_noise = 0.5;
  if (fibre < 1.0 && grain_span < 1.0) {
    bark_noise =
        mix(0.5, soi_noise3(bark_coord), 1.0 - smoothstep(0.35, 1.0, grain_span));
  }
  vec3 bark_dark = vec3(0.184, 0.122, 0.086);
  vec3 bark_mid = vec3(0.32, 0.215, 0.131);
  vec3 bark_color = mix(bark_mid, bark_dark, scars * 0.55);
  bark_color *= 0.86 + bark_noise * 0.24;
  bark_color = mix(bark_color, vec3(0.401, 0.272, 0.175), v_bark_seed * 0.35);
  bark_color *= mix(0.78, 1.0, smoothstep(0.0, 0.10, v_local_pos.y));

  vec3 fibre_color = mix(straw_dark * 1.2, straw_light, straw_grain * 0.7);
  vec3 woody = mix(bark_color, fibre_color, fibre);
  vec3 frond_color = mix(dead_color, leaf_color, live * (1.0 - v_corruption));
  vec3 base_color = mix(woody, frond_color, frond) * trunk.tone;
  if (v_corruption > 0.02) {
    base_color = mix(base_color,
                     vec3(0.20, 0.18, 0.17),
                     smoothstep(0.05, 0.80, v_corruption) * 0.78);
  }

  float ndl = dot(geometric_normal, l);
  float wrap = clamp((ndl + 0.30) / 1.30, 0.0, 1.0);
  wrap *= wrap * (3.0 - 2.0 * wrap);
  float backlight = max(-ndl, 0.0);

  vec3 sun = environment_primary_color() * environment_primary_intensity();
  vec3 sky = environment_sky_color();
  vec3 illumination = environment_ambient_light(geometric_normal) +
                      soi_key_light(geometric_normal) +
                      soi_canopy_scatter(geometric_normal) * frond * 0.6;

  float sun_catch = smoothstep(0.45, 1.0, wrap) * live * (1.0 - leaflet_gap * 0.6) *
                    (1.0 - v_corruption);
  base_color = mix(base_color, frond_sun, sun_catch * 0.35);

  float crown_shade = (1.0 - along) * (1.0 - along) * frond * 0.50;
  float hemi = clamp(geometric_normal.y * 0.5 + 0.5, 0.0, 1.0);
  float ao = mix(0.78, 1.0, hemi) * (1.0 - crown_shade);
  ao *= mix(1.0, 0.82, (1.0 - frond) * fibre);

  vec3 color = base_color * illumination * ao * environment_exposure();

  float translucency = backlight * live * (0.22 + along * 0.75) *
                       (1.0 - leaflet_gap * 0.5) * (1.0 - 0.95 * v_corruption);
  color +=
      leaf_color * soi_leaf_transmission(translucency) * sun * environment_exposure();

  vec3 half_dir = soi_specular_half(l, view_dir);
  float waxy = pow(max(dot(geometric_normal, half_dir), 0.0), 24.0) * live * 0.10;
  float rim = pow(1.0 - min(abs(dot(geometric_normal, view_dir)), 1.0), 4.0) *
              mix(0.029, 0.059, frond);
  color += sun * waxy;
  color += sky * rim;

  color = apply_directional_shadow(color, v_world_pos, geometric_normal);
  color += base_color * ao * local_lighting(v_world_pos, geometric_normal);
  color = apply_visibility_world_shading(color, v_world_pos.xz);
  frag_color = vec4(color, 1.0);
}
