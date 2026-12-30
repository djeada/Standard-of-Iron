#version 330 core
#include "frame_data.glsl"
layout(location = 0) in vec3 a_position;
layout(location = 2) in vec2 a_tex_coord;
layout(location = 3) in mat4 a_mvp;
layout(location = 7) in vec4 a_shape;
layout(location = 8) in float a_seed;

out vec2 v_uv;
flat out float v_radius;
flat out float v_alpha_scale;
flat out float v_seed;

void main() {
  v_uv = a_tex_coord;
  v_radius = a_shape.x;
  v_alpha_scale = a_shape.y;
  v_seed = a_seed;
  float s = sin(a_shape.z);
  float c = cos(a_shape.z);
  vec2 local = vec2(a_position.x * a_shape.w, a_position.z);
  vec2 rotated = vec2(local.x * c - local.y * s, local.x * s + local.y * c);
  gl_Position = soi_stable_depth(a_mvp * vec4(rotated.x, a_position.y, rotated.y, 1.0));
}
