#version 330 core
#include "environment_lighting.glsl"

layout(location = 0) in vec3 a_pos;
// The number of the spray and across its twigs as the fraction, how far along it, and
// how open to the sky, which is below 0 on wood.
layout(location = 1) in vec3 a_spray;
layout(location = 2) in vec3 a_normal;
layout(location = 3) in vec4 a_pos_scale;
layout(location = 4) in vec4 a_color_sway;
layout(location = 5) in vec4 a_rotation;

#include "frame_data.glsl"
#include "lens_crown.glsl"
#include "shrine_corruption.glsl"
uniform float u_time;
uniform float u_wind_strength;
uniform float u_wind_speed;

out vec3 v_world_pos;
out vec3 v_normal;
out vec3 v_color;
out vec3 v_spray;
out vec3 v_local_pos;
flat out float v_own;
flat out float v_needle_seed;
flat out float v_bark_seed;
flat out float v_corruption;
flat out float v_lens_inside;

void main() {
  const float TWO_PI = 6.2831853;

  float scale = a_pos_scale.w;
  vec3 world_pos = a_pos_scale.xyz;
  float corruption = sample_shrine_corruption(world_pos.xz);
  float sway_phase = a_color_sway.a;
  float rotation = a_rotation.x;
  float silhouette_seed = a_rotation.y;
  float needle_seed = a_rotation.z;
  float bark_seed = a_rotation.w;

  vec3 model_pos = a_pos;
  float source_radius = length(a_pos.xz);

  float foliage_mask = step(0.0, a_spray.z);
  // What sets this spray apart from the others.
  float own = fract(floor(a_spray.x) * 0.618034);

  float aspect_w = mix(0.78, 1.22, needle_seed);
  float aspect_h = mix(1.08, 0.92, needle_seed) *
                   mix(0.86, 1.16, fract(bark_seed * 7.31 + silhouette_seed * 3.17));
#ifndef SOI_CYPRESS
  aspect_w *= mix(0.76, 1.12, silhouette_seed);
#endif
  // Stretch the stem and crown together so shorter trees never expose
  // the top of the trunk. Only the branches spread outward.
  float spread = mix(1.0, aspect_w, foliage_mask);
  model_pos.xz *= spread;
  model_pos.y *= aspect_h;
  if (corruption > 0.02) {
    model_pos.xz *= mix(1.0, mix(1.0, 0.36, foliage_mask), corruption);
    model_pos.y -= corruption * foliage_mask * 0.055;
  }

  // Change the azimuth gradually up the crown. Branch whorls keep their
  // individual shapes while neighbouring instances expose different gaps.
  float twist = (silhouette_seed - 0.5) * a_pos.y * 0.85;
#ifndef SOI_CYPRESS
  // Even a planted row with a shared yaw has different branch directions.
  // Longer outer branches dip more on older, broader trees.
  twist += bark_seed * TWO_PI;
  model_pos.y -= foliage_mask * source_radius * (needle_seed - 0.4) * 0.14;
#endif
  mat2 crown_turn = mat2(cos(twist), -sin(twist), sin(twist), cos(twist));
  model_pos.xz = crown_turn * model_pos.xz;

  float lean_norm = clamp(a_pos.y / 1.30, 0.0, 1.0);
  float lean_angle = (silhouette_seed - 0.5) * 0.18;
  float lean_yaw = bark_seed * TWO_PI;
  model_pos.x += cos(lean_yaw) * lean_angle * lean_norm;
  model_pos.z += sin(lean_yaw) * lean_angle * lean_norm;

  float height_factor = clamp(model_pos.y, 0.0, 1.1);
  vec3 local_pos = model_pos * scale;

  float wind_time = u_time * u_wind_speed;
  float bend = height_factor * height_factor;
  // The canopy follows the leading edge of the gust with a small lag.
  float gust = wind_gust(world_pos.xz, u_time * u_wind_speed - 0.45);
  float sway =
      (gust + 0.32 * sin(wind_time * 0.48 + sway_phase)) * u_wind_strength * bend;
  float secondary =
      sin(wind_time * 0.73 + sway_phase * 1.71 + 1.4) * u_wind_strength * 0.34 * bend;

  float reach = foliage_mask * smoothstep(0.04, 0.39, source_radius);
  float sway_influence = mix(0.105, 0.20, reach) * scale;
  vec2 wind_offset =
      (surface_wind_direction() * sway + surface_wind_cross() * secondary) *
      sway_influence;
  float branch_flex =
      foliage_mask * smoothstep(0.10, 0.48, source_radius) * mix(0.35, 1.0, a_spray.y);
  // Every bough nods in its own time.
  float branch_flutter =
      sin(wind_time * 2.45 + (own * 3.0 + needle_seed) * TWO_PI + sway_phase) *
      sin(wind_time * 0.91 + (own * 1.7 + silhouette_seed) * TWO_PI);
  wind_offset += surface_wind_cross() * branch_flutter * branch_flex * gust *
                 u_wind_strength * (0.018 * scale);
  local_pos.y -= abs(sway) * 0.012 * reach * scale;

  vec3 local_normal = a_normal / vec3(spread, aspect_h, spread);
  local_normal.xz = crown_turn * local_normal.xz;
  local_normal = normalize(local_normal);

  float cos_r = cos(rotation);
  float sin_r = sin(rotation);
  mat2 rot = mat2(cos_r, -sin_r, sin_r, cos_r);

  vec2 rotated_xz = rot * local_pos.xz + wind_offset;
  local_pos = vec3(rotated_xz.x, local_pos.y, rotated_xz.y);

  vec2 rotated_normal_xz = rot * local_normal.xz;
  vec3 final_normal =
      normalize(vec3(rotated_normal_xz.x, local_normal.y, rotated_normal_xz.y));

  v_world_pos = local_pos + world_pos;
  v_normal = final_normal;
  v_color = a_color_sway.rgb;
  v_spray = vec3(fract(a_spray.x), a_spray.yz);
  v_own = own;
  v_needle_seed = needle_seed;
  v_bark_seed = bark_seed;
  v_local_pos = model_pos;
  v_corruption = corruption;

#ifdef SOI_CYPRESS
  v_lens_inside = soi_lens_in_crown(a_pos_scale, 0.72, 0.26, 0.62);
#else
  v_lens_inside = soi_lens_in_crown(a_pos_scale, 0.72, 0.48, 0.62);
#endif
  gl_Position = soi_stable_depth(u_frame_view_proj * vec4(v_world_pos, 1.0));
}
