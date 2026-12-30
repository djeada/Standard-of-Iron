#version 330 core
#include "road_edge.glsl"

in vec2 v_tex_coord;

uniform int u_surface_kind;

// Nobody sees this. It says where a road hides the ground, which need not be painted
// there.
void main() {
  if (v_tex_coord.y < road_solid_from(u_surface_kind)) {
    discard;
  }
}
