#version 330 core
#include "environment_lighting.glsl"
#include "frame_data.glsl"
#include "noise.glsl"

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec2 a_tex_coord;

uniform mat4 u_mvp;
uniform mat4 u_model;
uniform float u_time;
uniform float u_wind_strength;

out vec3 v_world_pos;
out vec3 v_normal;
out vec2 v_tex_coord;
out float v_billow;
out float v_cloth_depth;
out float v_banner_seed;

void main() {
  vec3 pos = a_position;
  float u = clamp(a_tex_coord.x, 0.0, 1.0);
  float v = clamp(a_tex_coord.y, 0.0, 1.0);

  vec2 world_anchor = vec2(u_model[3].x, u_model[3].z);
  // Keep textile detail attached to a moving standard. The breeze, not
  // a hash of the current terrain tile, supplies the spatial variation.
  vec2 size = vec2(length(u_model[0].xyz), length(u_model[2].xyz));
  float banner_seed = soi_hash12_9f6e8e(floor(size * 100.0 + 0.5));
  float spatial_phase = banner_seed * 6.2831853 + dot(world_anchor, vec2(0.31, 0.23));
  float wind = clamp(u_wind_strength, 0.0, 1.35);

  float attached = smoothstep(0.015, 0.16, u);
  float free_edge = attached * pow(u, 1.15);
  float free_edge_sq = free_edge * free_edge;
  float gust = 0.32 + 0.68 * wind_gust(world_anchor, u_time * 1.4);

  float primary_phase = -u_time * 1.45 + u * 5.4 + v * 1.25 + spatial_phase;
  float cross_phase = -u_time * 2.85 + u * 10.8 - v * 4.1 + spatial_phase * 1.7;
  float flutter_phase = -u_time * 6.1 + u * 18.0 + v * 7.0 + spatial_phase * 2.3;

  float primary_amp = wind * gust * free_edge * mix(0.040, 0.110, u);
  float cross_amp = wind * gust * free_edge * (0.012 + free_edge_sq * 0.018);
  float flutter_amp = wind * gust * free_edge_sq * 0.008;
  float billow = sin(primary_phase) * primary_amp + sin(cross_phase) * cross_amp +
                 sin(flutter_phase) * flutter_amp;

  float lower_weight = smoothstep(0.38, 1.0, v);

  float sag = free_edge * (0.018 + lower_weight * 0.022) / (1.0 + wind * gust);
  float vertical_flutter = sin(cross_phase + 1.25) * wind * gust * free_edge_sq * 0.007;

  pos.y += billow;
  pos.z += sag + vertical_flutter;
  pos.x -= wind * free_edge_sq * (0.012 + abs(billow) * 0.050);

  float d_depth_dx = cos(primary_phase) * primary_amp * 5.4 +
                     cos(cross_phase) * cross_amp * 10.8 +
                     cos(flutter_phase) * flutter_amp * 18.0;
  float d_depth_dz = cos(primary_phase) * primary_amp * 1.25 -
                     cos(cross_phase) * cross_amp * 4.1 +
                     cos(flutter_phase) * flutter_amp * 7.0;
  vec3 cloth_normal = normalize(vec3(-d_depth_dx, 1.0, -d_depth_dz));

  v_world_pos = vec3(u_model * vec4(pos, 1.0));
  v_normal = normalize(mat3(transpose(inverse(u_model))) * cloth_normal);
  v_tex_coord = a_tex_coord;
  v_billow = billow;
  v_cloth_depth = u;
  v_banner_seed = banner_seed;

  gl_Position = soi_stable_depth(u_mvp * vec4(pos, 1.0));
}
