#ifndef BODY_CUTS_GLSL
#define BODY_CUTS_GLSL

#include "bare_plaster.glsl"
#include "noise.glsl"

// Where weapons have struck the paint off a man who fights alone, up to four places,
// first to last. render/creature/cut_marks.h packs each into a whole number.
const float k_highest_cut = 2.2;
const float k_half_turn = 3.14159265;

// `at` is a point of the resting figure, whose surface is unrolled round its middle.
vec3 apply_cuts(vec3 base, int material_id, int color_role, vec3 at, vec4 cuts) {
  if (cuts.x < 1.0 || !can_lose_paint(material_id, color_role)) {
    return base;
  }
  float round_him = atan(at.x, at.z);
  float girth = max(length(at.xz), 0.07);
  float bare = 0.0;
  float edge_of_paint = 0.0;
  float scored = 0.0;
  for (int i = 0; i < 4; ++i) {
    float rest = cuts[i];
    if (rest < 1.0) {
      break;
    }
    float drawn = (mod(rest, 16.0) - 1.0) / 14.0;
    rest = floor(rest / 16.0);
    float slant = mod(rest, 32.0) * k_half_turn / 32.0;
    rest = floor(rest / 32.0);
    float height = mod(rest, 128.0) * k_highest_cut / 127.0;
    float bearing = floor(rest / 128.0) * k_half_turn / 64.0;

    float aside = mod(round_him - bearing + 3.0 * k_half_turn, 2.0 * k_half_turn);
    vec2 from_it = vec2((aside - k_half_turn) * girth, at.y - height);
    vec2 edge = vec2(cos(slant), sin(slant));
    float along = dot(from_it, edge);
    float across = dot(from_it, vec2(-edge.y, edge.x));
    float seed = bearing * 7.0 + height * 13.0;
    float chipped = soi_noise2(from_it * 46.0 + seed) - 0.5;

    // The paint is off along the way the edge went, in chips and not in a line.
    float reach = mix(0.045, 0.17, drawn);
    float share = along / reach;
    float inside = 0.030 * (1.0 - share * share) + 0.036 * chipped - abs(across);
    bare = max(bare, smoothstep(-0.0015, 0.0015, inside));
    edge_of_paint = max(edge_of_paint, smoothstep(-0.0070, -0.0015, inside));

    // The mark of the edge itself in the plaster.
    float line = 0.0032 * (1.0 - share * share);
    scored = max(scored, smoothstep(-0.0015, 0.0015, line - abs(across)));
  }
  vec3 shaded = mix(base, base * 0.52, edge_of_paint);
  return mix(shaded, k_bare_plaster * mix(1.0, 0.66, scored), bare);
}

#endif
