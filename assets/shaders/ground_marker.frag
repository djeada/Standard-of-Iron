#version 330 core

in vec2 v_shape_coord;
flat in vec2 v_half_size;
in vec3 v_round;
in vec3 v_color;
in float v_alpha;
in float v_pattern;
in float v_flags;
in float v_phase;

uniform vec4 u_pattern_table[12];
uniform float u_time;

out vec4 frag_color;

const float k_band_inner = 0.0;
const float k_band_outer = 1.0;

float soft_band(float value, float low, float high, float feather) {
  return smoothstep(low - feather, low + feather, value) *
         (1.0 - smoothstep(high - feather, high + feather, value));
}

float band_coverage(float value, float low, float high, float pixel_span) {
  float feather = max(pixel_span * 0.75, 0.02);
  float fill = clamp((high - low) / max(pixel_span, 1e-4), 0.0, 1.0);
  return soft_band(value, low, high, feather) * fill;
}

float dash_gate(float angle, float dash_count, float duty, float feather) {
  if (dash_count <= 1.0 && duty >= 0.999) {
    return 1.0;
  }
  float slot = fract(angle * dash_count);
  return 1.0 - smoothstep(duty - feather, duty + feather, slot);
}

// GroundMarkerShape. Ring pattern IDs are always non-negative.
const int k_adjusted = 2;
const int k_blocked = 3;
const int k_facing = 4;
const int k_refused_plot = 6;

float segment_distance(vec2 p, vec2 a, vec2 b) {
  vec2 ab = b - a;
  return length(p - a - ab * clamp(dot(p - a, ab) / dot(ab, ab), 0.0, 1.0));
}

// A dark keyline keeps a pale stroke legible over sand as well as grass.
// This pass is flat ink, with no emission, pulse or lighting dependence.
vec4 ink(float d, float strength, float wash, float pixel) {
  float line = 1.0 - smoothstep(-0.55 * pixel, 0.55 * pixel, d);
  float edge = 1.0 - smoothstep(0.35 * pixel, 1.55 * pixel, d);
  float alpha = max(wash, mix(edge * 0.68, 1.0, line) * strength);
  vec3 color = mix(vec3(0.065, 0.07, 0.085), v_color, max(line, 1.0 - edge));
  return vec4(color, alpha * v_alpha);
}

// Lime trickles out of a sack: the line swells and thins a little on its way.
float trickle(float along) {
  return 0.55 * sin(along * 3.1) + 0.30 * sin(along * 7.7 + 1.3) +
         0.15 * sin(along * 17.0 + 4.1);
}

vec4 plot_mark(bool refused) {
  vec2 p = v_shape_coord;
  float pixel = clamp(max(length(dFdx(p)), length(dFdy(p))), 0.008, 0.15);
  vec2 side = abs(p) - v_half_size;
  float along = side.x > side.y ? p.y : p.x + 11.0;
  float width = max(0.075, pixel * 1.25) * (1.0 + 0.16 * trickle(along));
  float d = abs(max(side.x, side.y)) - width;
  if (refused) {
    // Every stroke starts at a corner, so that the corners stay readable.
    float half_side = side.x > side.y ? v_half_size.y : v_half_size.x;
    float from_corner = half_side - abs(side.x > side.y ? p.y : p.x);
    float strokes = max(1.0, floor(half_side / 0.9 + 0.5));
    float step_length = half_side / (strokes - 0.5);
    float inside =
        abs(mod(from_corner + step_length * 0.5, step_length) - step_length * 0.5);
    d = max(d, inside - step_length * 0.29);
  }
  return ink(d, 1.0, 0.0, pixel);
}

vec4 formation_mark(int kind) {
  vec2 p = v_shape_coord;
  float pixel = clamp(max(length(dFdx(p)), length(dFdy(p))), 0.008, 0.15);
  float stroke = max(0.026, pixel * 0.76);
  if (kind == k_facing) {
    // A solid, notched spearhead stays distinct from the open slot chevrons.
    float along = p.y + v_half_size.y;
    float to_tip = v_half_size.y - p.y;
    float head = max(abs(p.x) - to_tip * 0.78, to_tip - 0.58 - abs(p.x) * 0.40);
    float pivot = abs(length(vec2(p.x, along)) - 0.17);
    float shaft = max(abs(p.x), max(0.17 - along, 0.35 - to_tip));
    if (v_half_size.y > 1.8) {
      shaft = max(shaft, 0.11 - abs(mod(along, 0.82) - 0.41));
    }
    float d = min(head, min(pivot, shaft) - stroke * 1.28);
    return ink(d, 1.0, 0.0, pixel);
  }

  float size = min(v_half_size.x, v_half_size.y);
  vec2 side = abs(p) - v_half_size;
  float cut = min(0.28, size * 0.22);
  float frame = max(max(side.x, side.y), (side.x + side.y + cut) * 0.7071);
  bool front = p.y > 0.0 && side.y >= side.x;
  bool corner = min(side.x, side.y) > -min(size * 0.52, 0.70);
  float weight = front ? 1.65 : corner ? 1.2 : 0.86;
  float strength = front || corner ? 0.98 : 0.62;
  float wash =
      (1.0 - smoothstep(-pixel, pixel, frame)) * (kind == k_blocked ? 0.12 : 0.055);
  float d = abs(frame) - stroke * weight;
  float mark_size = max(0.025, min(size * 0.38, 0.55));
  vec2 sign_pos = vec2(abs(p.x), v_half_size.y - p.y);
  float symbol =
      segment_distance(sign_pos, vec2(0.0, 0.0), mark_size * vec2(1.0, 0.65));
  if (kind == k_adjusted) {
    symbol = abs(sign_pos.x + abs(sign_pos.y - mark_size) - mark_size) * 0.7071;
  } else if (kind == k_blocked) {
    symbol = segment_distance(abs(p), vec2(0.0), vec2(mark_size));
  }
  float glyph = symbol - stroke * 1.45;
  return ink(min(d, glyph), glyph < d ? 1.0 : strength, wash, pixel);
}

void main() {
  if (v_pattern < 0.0) {
    int kind = int(-v_pattern + 0.5);
    frag_color =
        kind > k_facing ? plot_mark(kind == k_refused_plot) : formation_mark(kind);
    return;
  }

  int pattern_index = int(v_pattern + 0.5);
  vec4 spec_a = u_pattern_table[pattern_index * 2];
  vec4 spec_b = u_pattern_table[pattern_index * 2 + 1];

  float dash_count = spec_a.x;
  float dash_duty = spec_a.y;
  float second_start = spec_a.z;
  float second_end = spec_a.w;
  float tick_count = spec_b.x;
  float tick_length = spec_b.y;

  float angle = v_shape_coord.x;
  // The mesh is a polygon and the ring is not.
  float radial = 1.0 + (length(v_round.xy) - v_half_size.x) / v_round.z;

  float radial_span = fwidth(radial);
  float angular_feather = max(fwidth(angle) * dash_count, 0.004);

  float main_band = band_coverage(radial, k_band_inner, k_band_outer, radial_span);
  main_band *= dash_gate(angle, dash_count, dash_duty, angular_feather);

  float coverage = main_band;

  if (second_end > second_start) {
    coverage =
        max(coverage, band_coverage(radial, second_start, second_end, radial_span));
  }

  if (tick_count > 0.0) {
    float tick_slot = abs(fract(angle * tick_count + 0.5) - 0.5) * 2.0;
    float tick_gate = 1.0 - smoothstep(0.12, 0.2, tick_slot);
    float tick_band =
        band_coverage(radial, k_band_inner, k_band_outer + tick_length, radial_span);
    coverage = max(coverage, tick_band * tick_gate);
  }

  float glow_center = (k_band_inner + k_band_outer) * 0.5;

  float glow = exp(-pow(abs(radial - glow_center) / 1.05, 2.0)) * 0.28;

  glow *= clamp(2.5 / max(radial_span, 1e-4), 0.0, 1.0);

  bool focused = v_flags >= 0.5;
  float pulse = focused ? 0.86 + 0.14 * sin(u_time * 3.6 + v_phase) : 1.0;

  float alpha = (coverage + glow * (focused ? 0.9 : 0.55)) * v_alpha * pulse;
  if (alpha <= 0.004) {
    discard;
  }

  vec3 color = v_color * (1.0 + coverage * (focused ? 0.55 : 0.28));
  frag_color = vec4(color, clamp(alpha, 0.0, 1.0));
}
