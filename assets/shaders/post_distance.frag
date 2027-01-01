#version 330 core
#include "post_depth.glsl"

uniform sampler2D u_depth;
// How many pixels of the picture lie along each side of one of these.
uniform int u_stride;

out vec4 frag_color;

// How many metres into the picture things lie. Small and in metres, it can be looked up
// many times over by whoever asks what stands around a place.
void main() {
  frag_color = vec4(
      soi_linear_depth(texelFetch(u_depth, ivec2(gl_FragCoord.xy) * u_stride, 0).r));
}
