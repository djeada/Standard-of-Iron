// All fire burns by this file: a torch, a bowl on a pillar, a campfire, a house alight
// or a man. There are two kinds. Soul fire is common fire with its red and blue
// exchanged, and an effect says which one it is by its color. See render/frame/fire.h.
#include "noise.glsl"

float fire_soul(vec3 color) {
  return color.b > color.r ? 1.0 : 0.0;
}

vec3 fire_kind(vec3 common_fire, float soul) {
  return mix(common_fire, common_fire.bgr, soul);
}

// From soot over embers to white heat.
vec3 fire_ramp(float temperature, float soul) {
  float t = clamp(temperature, 0.0, 1.0);
  vec3 color = mix(
      vec3(0.045, 0.030, 0.026), vec3(0.62, 0.075, 0.012), smoothstep(0.02, 0.28, t));
  color = mix(color, vec3(1.45, 0.42, 0.045), smoothstep(0.24, 0.56, t));
  color = mix(color, vec3(2.30, 1.15, 0.18), smoothstep(0.54, 0.80, t));
  color = mix(color, vec3(3.10, 2.45, 1.65), smoothstep(0.80, 1.0, t));
  return fire_kind(color, soul);
}

// One upright tongue on a card that faces the eye: `across` runs from -1 to 1 and `up`
// from its foot to its tip. The fourth value is how much of it covers what is behind.
vec4 fire_tongue(float across, float up, float clock, float seed, float soul) {
  // Broad licks carry the tongue sideways, small ones tear its edge.
  float licks = soi_fbm_23e5ab(vec2(across * 1.1 + seed * 17.0, up * 1.8 - clock));
  float tears = soi_fbm_23e5ab(vec2(across * 3.0 - seed * 9.0, up * 3.6 - clock * 1.9));
  float bent = across + ((licks - 0.5) * 1.05 + (tears - 0.5) * 0.40) * up;
  float girth = 0.70 * pow(max(1.0 - up, 0.0), 0.72) * smoothstep(-0.05, 0.20, up);
  float depth = 1.0 - abs(bent) / max(girth, 0.02);
  depth += (tears - 0.5) * (0.35 + 1.25 * up) - 0.10 * up;

  float shape = smoothstep(0.02, 0.24, depth) * smoothstep(0.0, 0.07, up) *
                (1.0 - smoothstep(0.84, 1.0, up)) *
                (1.0 - smoothstep(0.86, 1.0, abs(across)));
  float heat =
      clamp(0.40 + 0.62 * depth - 0.34 * up + 0.16 * (licks - 0.5), 0.26, 0.92);
  return vec4(fire_ramp(heat, soul), shape * mix(0.92, 0.70, up));
}
