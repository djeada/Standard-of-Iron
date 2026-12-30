#version 330 core
#include "frame_data.glsl"

// A card that stands in the gate. Its place is in half-widths of the gate: across from
// the middle, and up from the ground.
layout(location = 0) in vec3 a_position;

uniform mat4 u_view_proj;
uniform vec3 u_sill;
uniform vec3 u_along;
uniform float u_half_width;

out vec2 v_place;
out vec3 v_world_pos;

void main() {
  v_place = a_position.xy;
  v_world_pos =
      u_sill + (u_along * a_position.x + vec3(0.0, a_position.y, 0.0)) * u_half_width;
  gl_Position = soi_stable_depth(u_view_proj * vec4(v_world_pos, 1.0));
}
