#version 330 core
#include "post_depth.glsl"

in vec2 v_uv;

uniform sampler2D u_depth;
uniform sampler2D u_occlusion;
uniform vec2 u_step;

out vec4 frag_color;

const int k_reach = 4;

float linear_depth(vec2 uv) {
  return soi_linear_depth(textureLod(u_depth, uv, 0.0).r);
}

// Smooths the grain of the shade along one axis without carrying it over an edge. The
// ground recedes evenly, so what counts is how far a neighbour leaves that slope.
void main() {
  float here = linear_depth(v_uv);
  float ahead = linear_depth(v_uv + u_step) - here;
  float behind = here - linear_depth(v_uv - u_step);
  float slope = abs(ahead) < abs(behind) ? ahead : behind;
  float tolerance = max(here * 0.012, 0.05);
  float sum = textureLod(u_occlusion, v_uv, 0.0).r;
  float weights = 1.0;
  for (int i = 1; i <= k_reach; ++i) {
    float fade = exp(-0.12 * float(i * i));
    for (int side = -1; side <= 1; side += 2) {
      float at = float(i * side);
      vec2 uv = v_uv + u_step * at;
      float leaves = abs(linear_depth(uv) - here - slope * at);
      float weight = fade * (1.0 - smoothstep(0.35 * tolerance, tolerance, leaves));
      sum += textureLod(u_occlusion, uv, 0.0).r * weight;
      weights += weight;
    }
  }
  frag_color = vec4(vec3(sum / weights), 1.0);
}
