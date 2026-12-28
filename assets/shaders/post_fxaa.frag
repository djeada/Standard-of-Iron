#version 330 core

in vec2 v_uv;

uniform sampler2D u_source;
uniform vec2 u_inverse_resolution;

out vec4 frag_color;

const float k_edge_threshold_min = 0.0312;
const float k_edge_threshold_max = 0.125;
const vec3 k_fxaa_luma = vec3(0.2126, 0.7152, 0.0722);

float sample_luma(vec2 uv) {
  return dot(textureLod(u_source, uv, 0.0).rgb, k_fxaa_luma);
}

void main() {
  vec2 dx = vec2(u_inverse_resolution.x, 0.0);
  vec2 dy = vec2(0.0, u_inverse_resolution.y);
  vec3 center = texture(u_source, v_uv).rgb;
  vec3 north = texture(u_source, v_uv + dy).rgb;
  vec3 south = texture(u_source, v_uv - dy).rgb;
  vec3 east = texture(u_source, v_uv + dx).rgb;
  vec3 west = texture(u_source, v_uv - dx).rgb;
  float c = dot(center, k_fxaa_luma);
  float n = dot(north, k_fxaa_luma);
  float s = dot(south, k_fxaa_luma);
  float e = dot(east, k_fxaa_luma);
  float w = dot(west, k_fxaa_luma);
  float low = min(c, min(min(n, s), min(e, w)));
  float high = max(c, max(max(n, s), max(e, w)));
  float contrast = high - low;
  float threshold = max(k_edge_threshold_min, high * k_edge_threshold_max);
  if (contrast <= threshold) {
    frag_color = vec4(center, 1.0);
    return;
  }

  float nw = sample_luma(v_uv - dx + dy);
  float ne = sample_luma(v_uv + dx + dy);
  float sw = sample_luma(v_uv - dx - dy);
  float se = sample_luma(v_uv + dx - dy);

  // The strongest curvature is ACROSS the edge. A near-diagonal edge
  // needs both directions, without flipping between neighbours as it moves.
  float across_x =
      abs(nw + ne - 2.0 * n) + 2.0 * abs(w + e - 2.0 * c) + abs(sw + se - 2.0 * s);
  float across_y =
      abs(nw + sw - 2.0 * w) + 2.0 * abs(n + s - 2.0 * c) + abs(ne + se - 2.0 * e);
  float total = max(across_x + across_y, 1e-5);
  float diagonal = 2.0 * min(across_x, across_y) / total;
  vec3 neighbours = mix(north + south, east + west, across_x / total) * 0.5;

  // A straight edge needs no softening. Increase coverage around steps
  // and isolated glints, leaving narrow continuous lines legible.
  float average = (n + s + e + w) * 0.25;
  float isolated = smoothstep(0.42, 0.95, abs(average - c) / contrast);
  float coverage = mix(0.48 * diagonal, 0.58, isolated);
  coverage *= smoothstep(threshold, 2.0 * threshold, contrast);
  frag_color = vec4(mix(center, neighbours, coverage), 1.0);
}
