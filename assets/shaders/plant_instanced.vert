#version 330 core
#include "environment_lighting.glsl"

layout(location = 0) in vec3 a_pos;
// The number of the leaf and across it as the fraction, how far along it, and how open
// to the sky, which is below 0 on wood.
layout(location = 1) in vec3 a_spray;
layout(location = 2) in vec3 a_normal;
layout(location = 3) in vec4 a_pos_scale;
layout(location = 4) in vec4 a_color_sway;
layout(location = 5) in vec4 a_type_params;

#include "frame_data.glsl"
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
flat out float v_seed;
flat out float v_kind;
flat out float v_corruption;

void main() {
  const float TWO_PI = 6.2831853;

  float scale = a_pos_scale.w;
  vec3 world_pos = a_pos_scale.xyz;
  float rotation = a_type_params.y;
  float sway_strength = a_type_params.z;
  float sway_speed = a_type_params.w;
  float sway_phase = a_color_sway.a;
  // Its place in the world sets every plant apart.
  float seed = fract(sin(dot(world_pos.xz, vec2(12.9898, 78.233))) * 43758.5453);
  float own = fract(floor(a_spray.x) * 0.618034);

  vec3 model_pos = a_pos;
  float aspect = mix(0.84, 1.20, fract(seed * 7.13));
  model_pos.xz *= aspect;
  float lean_yaw = fract(seed * 3.71) * TWO_PI;
  float height = clamp(a_pos.y, 0.0, 1.0);
  model_pos.xz += vec2(cos(lean_yaw), sin(lean_yaw)) * (height * height * 0.12 * seed);

  float cos_r = cos(rotation);
  float sin_r = sin(rotation);
  mat2 rot = mat2(cos_r, -sin_r, sin_r, cos_r);
  model_pos.xz = rot * model_pos.xz;

  float time = u_time * u_wind_speed;
  float gust = wind_gust(world_pos.xz, time);
  float flutter = sin(time * sway_speed * 2.1 + sway_phase + own * TWO_PI);
  float flex = sway_strength * u_wind_strength * mix(height, a_spray.y, 0.35) * height;
  vec2 drift = surface_wind_direction() * (gust + 0.20 * flutter) +
               surface_wind_cross() * (0.30 * gust * flutter);
  model_pos.xz += drift * (0.15 * flex);

  vec3 normal = a_normal / vec3(aspect, 1.0, aspect);
  normal.xz = rot * normal.xz;

  v_world_pos = world_pos + model_pos * scale;
  v_normal = normalize(normal);
  v_color = a_color_sway.rgb;
  v_spray = vec3(fract(a_spray.x), a_spray.yz);
  v_local_pos = a_pos;
  v_own = own;
  v_seed = seed;
  v_kind = a_type_params.x;
  v_corruption = sample_shrine_corruption(world_pos.xz);
  gl_Position = soi_stable_depth(u_frame_view_proj * vec4(v_world_pos, 1.0));
}
