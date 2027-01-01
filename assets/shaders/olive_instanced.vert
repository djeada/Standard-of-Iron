#version 330 core
#include "environment_lighting.glsl"

layout(location = 0) in vec3 a_pos;
// The number of the tuft and across its leaves as the fraction, how far along them, and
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
flat out float v_silver;
flat out float v_leaf_seed;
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
  float leaf_seed = a_rotation.z;
  float bark_seed = a_rotation.w;

  vec3 model_pos = a_pos;

  // What sets this tuft apart from the others.
  float own = fract(floor(a_spray.x) * 0.618034);

  float height_norm = clamp(a_pos.y / 1.10, 0.0, 1.0);
  float lean_angle = (silhouette_seed - 0.5) * 0.22;
  float lean_yaw = bark_seed * TWO_PI;
  model_pos.x += cos(lean_yaw) * lean_angle * height_norm * height_norm;
  model_pos.z += sin(lean_yaw) * lean_angle * height_norm * height_norm;

  float stretch = mix(1.02, 1.20, leaf_seed);
  float spread = mix(0.96, 1.10, fract(silhouette_seed * 7.31 + leaf_seed * 3.17));
  model_pos.y *= stretch;
  model_pos.xz *= spread;
  vec3 local_normal = normalize(a_normal / vec3(spread, stretch, spread));

  vec3 local_pos = model_pos * scale;

  float height_factor = clamp(a_pos.y / 1.10, 0.0, 1.0);
  float bend = height_factor * height_factor;
  float wind_time = u_time * u_wind_speed * 0.4;
  // The canopy follows the leading edge of the gust with a small lag.
  float gust = wind_gust(world_pos.xz, u_time * u_wind_speed - 0.45);
  float sway = (gust + 0.32 * sin(wind_time + sway_phase)) * u_wind_strength * bend;
  float sway2 = sin(wind_time * 1.7 + sway_phase * 2.3) * u_wind_strength * 0.38 * bend;

  float sway_amount = 0.16 * scale;
  vec2 wind_offset =
      (surface_wind_direction() * sway + surface_wind_cross() * sway2) * sway_amount;
  // Sample one continuous wind field across wood, twig and blade attachments.
  float reach = smoothstep(0.10, 0.54, length(model_pos.xz)) * bend;
  float ripple = sin(wind_time * 2.6 + dot(model_pos.xz, vec2(8.2, 5.6)) + sway_phase +
                     leaf_seed * TWO_PI);
  wind_offset +=
      surface_wind_cross() * ripple * reach * gust * u_wind_strength * (0.019 * scale);
  local_pos.y += (ripple * reach * u_wind_strength * 0.008 - abs(sway) * 0.010) * scale;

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
  // A gust turns the leaves over and runs through the grove as a wave of silver.
  v_silver = smoothstep(0.62, 1.0, fract(own * 5.0)) * 0.30 +
             smoothstep(0.10, 0.90, gust) * smoothstep(-0.2, 1.0, ripple) *
                 min(u_wind_strength, 1.0) * 0.45;
  v_leaf_seed = leaf_seed;
  v_bark_seed = bark_seed;
  v_local_pos = model_pos;
  v_corruption = corruption;

  v_lens_inside = soi_lens_in_crown(a_pos_scale, 0.88, 0.62, 0.42);
  gl_Position = soi_stable_depth(u_frame_view_proj * vec4(v_world_pos, 1.0));
}
