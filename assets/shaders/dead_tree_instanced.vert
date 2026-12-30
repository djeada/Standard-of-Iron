#version 330 core
#include "noise.glsl"

layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec4 a_pos_scale;
layout(location = 3) in vec4 a_color_rot;

#include "carved_vertex.glsl"
#include "frame_data.glsl"

out vec3 v_world_pos;
out vec3 v_normal;
out vec3 v_color;
out vec3 v_local_pos;
out float v_openness;
flat out float v_material;
flat out vec2 v_quarry_offset;

const float k_dead_tree_twist = 0.55;
const float k_dead_tree_lean = 0.16;

void main() {
  float scale = a_pos_scale.w;
  vec3 world_pos = a_pos_scale.xyz;
  float rotation = a_color_rot.a;

  float cos_r = cos(rotation);
  float sin_r = sin(rotation);
  mat2 rot = mat2(cos_r, -sin_r, sin_r, cos_r);

  float seed = soi_hash13_1c8396(world_pos * 0.173 + vec3(rotation, scale, 0.61));
  float seed_b = fract(seed * 7.31 + 0.19);
  float seed_c = fract(seed * 13.17 + 0.53);
  vec3 stretch =
      vec3(mix(0.80, 1.24, seed_b), mix(0.84, 1.20, seed), mix(0.80, 1.24, seed_c));
  vec3 shaped = a_pos * stretch;
  float twist_rate = (seed_c - 0.5) * k_dead_tree_twist;
  float twist = twist_rate * shaped.y;
  float twist_c = cos(twist);
  float twist_s = sin(twist);
  mat2 twist_rot = mat2(twist_c, -twist_s, twist_s, twist_c);
  shaped.xz = twist_rot * shaped.xz;
  float lean_angle = seed_b * 6.2831853;
  vec2 lean = vec2(cos(lean_angle), sin(lean_angle)) * (k_dead_tree_lean * seed);
  vec2 bend_slope = lean + twist_rate * vec2(shaped.z, -shaped.x);
  shaped.xz += lean * shaped.y;

  vec3 local_pos = shaped * scale;
  vec2 rotated_xz = rot * local_pos.xz;
  local_pos = vec3(rotated_xz.x, local_pos.y, rotated_xz.y);

  v_world_pos = local_pos + world_pos;

  // Inverse transpose of the stretch, height-dependent twist and lean.
  vec3 shaped_normal = a_normal / stretch;
  shaped_normal.xz = twist_rot * shaped_normal.xz;
  shaped_normal.y -= dot(shaped_normal.xz, bend_slope);
  vec2 rotated_normal_xz = rot * shaped_normal.xz;
  v_normal = normalize(vec3(rotated_normal_xz.x, shaped_normal.y, rotated_normal_xz.y));

  v_color = a_color_rot.rgb;
  v_local_pos = a_pos;
  v_quarry_offset = carved_quarry(world_pos);
  carved_unpack(a_normal, v_material, v_openness);

  gl_Position = soi_stable_depth(u_frame_view_proj * vec4(v_world_pos, 1.0));
}
