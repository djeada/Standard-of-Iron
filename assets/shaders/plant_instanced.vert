#version 330 core
#include "environment_lighting.glsl"

layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec2 a_tex_coord;
layout(location = 2) in vec3 a_normal;
layout(location = 3) in vec4 a_pos_scale;
layout(location = 4) in vec4 a_color_sway;
layout(location = 5) in vec4 a_type_params;

#include "frame_data.glsl"

uniform float u_time;
uniform float u_wind_strength;
uniform float u_wind_speed;

out vec3 v_world_pos;
out vec3 v_normal;
out vec3 v_color;
out vec2 v_tex_coord;
out float v_alpha;
out float v_height;
flat out float v_seed;
flat out float v_card_seed;
flat out float v_type;
out vec3 v_tangent;
out vec3 v_bitangent;

float h11(float n) {
  return fract(sin(n) * 43758.5453123);
}

float h31(vec3 p) {
  return fract(sin(dot(p, vec3(127.1, 311.7, 74.7))) * 43758.5453);
}

void main() {
  float scale = a_pos_scale.w;
  vec3 world_origin = a_pos_scale.xyz;

  float rotation = a_type_params.y;
  float sway_strength = a_type_params.z;
  float sway_speed = a_type_params.w;
  float sway_phase = a_color_sway.a;

  float seed = h31(world_origin * 0.173 + vec3(0.27, 0.49, 0.19));

  const float SIZE_MULT = 1.48;
  float size_jitter = mix(0.82, 1.24, h11(seed * 3.9));
  float final_scale = scale * SIZE_MULT * size_jitter;

  vec3 local_pos = a_pos * final_scale;
  if (a_type_params.x > 2.5) {
    local_pos.y *= 1.50;
  }
  float h = clamp(a_pos.y, 0.0, 1.0);
  float root_taper = mix(0.38, 1.0, smoothstep(0.0, 0.22, h));
  float crown_taper = mix(1.0, 0.76, smoothstep(0.68, 1.0, h));
  local_pos.xz *= root_taper * crown_taper;

  float lean_angle = (h11(seed * 2.1) - 0.5) * 0.18;
  float lean_yaw = h11(seed * 3.7) * 6.2831853;
  vec2 lean_dir = vec2(cos(lean_yaw), sin(lean_yaw));

  local_pos.xz += lean_dir * (h * h) * tan(lean_angle) * final_scale;

  float twist = (h11(seed * 5.5) - 0.5) * 0.30;
  float twist_angle = twist * h;

  float tc = cos(twist_angle);
  float ts = sin(twist_angle);
  mat2 tw = mat2(tc, -ts, ts, tc);

  local_pos.xz = tw * local_pos.xz;

  float cs = cos(rotation);
  float sn = sin(rotation);
  mat2 rot = mat2(cs, -sn, sn, cs);

  local_pos.xz = rot * local_pos.xz;

  float time = u_time * u_wind_speed;
  float gust = wind_gust(world_origin.xz, time);
  float flutter = sin(time * sway_speed + sway_phase + seed * 4.0);
  float flex = sway_strength * u_wind_strength * pow(h, 1.25);
  vec2 drift = surface_wind_direction() * (gust + 0.22 * flutter) +
               surface_wind_cross() * (0.25 * gust * flutter);
  local_pos.xz += drift * (0.11 * flex);
  v_world_pos = local_pos + world_origin;

  vec3 n = a_normal;
  n.xz = tw * n.xz;
  n.xz = rot * n.xz;
  v_normal = normalize(n);

  // U runs along each of the three cards, V runs from root to tip.
  v_bitangent = vec3(0.0, 1.0, 0.0);
  v_tangent = cross(v_bitangent, v_normal);

  v_height = h;
  // Keep the crossed cards related but give each its own outline.
  v_seed = seed;
  v_card_seed = fract(seed + dot(a_normal.xz, vec2(0.37, 0.19)));
  v_type = a_type_params.x;
  v_color = a_color_sway.rgb;
  v_tex_coord = a_tex_coord;

  v_alpha = 1.0 - smoothstep(0.49, 0.56, abs(a_tex_coord.x - 0.5));

  gl_Position = u_view_proj * vec4(v_world_pos, 1.0);
}
