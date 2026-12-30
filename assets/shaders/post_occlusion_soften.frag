#version 330 core

in vec2 v_uv;

// How much light a place gets, and how far into the picture it lies.
uniform sampler2D u_light;
uniform vec2 u_step;

out vec4 frag_color;

const int k_reach = 4;

vec2 light_at(vec2 uv) {
  return textureLod(u_light, uv, 0.0).rg;
}

// Smooths the grain of the shade along one axis without carrying it over an edge. The
// ground recedes evenly, so what counts is how far a neighbour leaves that slope.
void main() {
  vec2 here = light_at(v_uv);
  float ahead = light_at(v_uv + u_step).g - here.g;
  float behind = here.g - light_at(v_uv - u_step).g;
  float slope = abs(ahead) < abs(behind) ? ahead : behind;
  float tolerance = max(here.g * 0.012, 0.05);
  float sum = here.r;
  float weights = 1.0;
  for (int i = 1; i <= k_reach; ++i) {
    float fade = exp(-0.12 * float(i * i));
    for (int side = -1; side <= 1; side += 2) {
      float at = float(i * side);
      vec2 there = light_at(v_uv + u_step * at);
      float leaves = abs(there.g - here.g - slope * at);
      float weight = fade * (1.0 - smoothstep(0.35 * tolerance, tolerance, leaves));
      sum += there.r * weight;
      weights += weight;
    }
  }
  frag_color = vec4(sum / weights, here.g, 0.0, 1.0);
}
