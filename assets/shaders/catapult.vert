#version 330 core

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec2 a_tex_coord;

uniform mat4 u_mvp;
uniform mat4 u_model;
#include "frame_data.glsl"

out vec3 v_normal;
out vec2 v_tex_coord;
out vec3 v_world_pos;
out float v_material_region;

void main() {
  vec4 world_pos4 = u_model * vec4(a_position, 1.0);
  gl_Position = soi_stable_depth(u_frame_view_proj * world_pos4);
  v_normal = mat3(u_model) * a_normal;
  v_tex_coord = a_tex_coord;
  v_world_pos = world_pos4.xyz;

  if (v_world_pos.y < 0.25) {
    v_material_region = 0.0;
  } else if (v_world_pos.y < 0.55) {
    v_material_region = 1.0;
  } else {
    v_material_region = 2.0;
  }
}
