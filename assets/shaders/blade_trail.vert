#version 330 core
#include "frame_data.glsl"

// x: from the earlier instant to the later one. y: from the base of the blade
// to its point. z: which side of the line the point draws behind it.
layout(location = 0) in vec3 a_place;

// Where the blade was at both instants, and in w how much light is left there.
layout(location = 3) in vec4 a_from_base;
layout(location = 4) in vec4 a_from_tip;
layout(location = 5) in vec4 a_to_base;
layout(location = 6) in vec4 a_to_tip;
layout(location = 7) in vec3 a_color;

uniform mat4 u_view_proj;
uniform vec3 u_camera_pos;

out float v_along_blade;
out float v_line_side;
out float v_light;
flat out vec3 v_color;

const float k_line_half_width = 0.009;

void main() {
  vec4 base = mix(a_from_base, a_to_base, a_place.x);
  vec4 tip = mix(a_from_tip, a_to_tip, a_place.x);
  vec4 at = mix(base, tip, a_place.y);

  // The line turns its face to the eye: a thrust, or a cut seen along its own
  // plane, sweeps no surface but still leaves the line.
  vec3 side = cross(a_to_tip.xyz - a_from_tip.xyz, u_camera_pos - at.xyz);
  side *= inversesqrt(max(dot(side, side), 1.0e-12));
  at.xyz += side * a_place.z * k_line_half_width * mix(0.35, 1.0, at.w);

  v_along_blade = a_place.y;
  v_line_side = a_place.z;
  v_light = at.w;
  v_color = a_color;
  gl_Position = soi_stable_depth(u_view_proj * vec4(at.xyz, 1.0));
}
