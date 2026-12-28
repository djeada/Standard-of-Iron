#version 330 core

// The gate of the Iron Sepulcher: an arch torn in the air, rimmed with soul fire, and
// behind it a dark that turns and goes a long way back.
#include "fire_surface.glsl"

in vec2 v_place;
in vec3 v_world_pos;

uniform vec3 u_along;
uniform vec3 u_camera_pos;
uniform float u_openness;
uniform float u_time;
uniform float u_seed;

out vec4 frag_color;

const float k_spring = 1.05;
const float k_soul = 1.0;

vec2 turned(vec2 p, float angle) {
  float c = cos(angle);
  float s = sin(angle);
  return vec2(c * p.x - s * p.y, s * p.x + c * p.y);
}

// How far `p` is outside the arch, below nothing when it is inside. It opens as a slit
// that shoots up and is then pulled apart.
float outside_arch(vec2 p) {
  float tall = smoothstep(0.0, 0.45, u_openness);
  float wide = mix(0.035, 1.0, smoothstep(0.25, 1.0, u_openness));
  vec2 q = vec2(abs(p.x), p.y / max(tall, 0.01));
  float edge = q.y < k_spring ? q.x - wide
                              : length(vec2(q.x / wide, q.y - k_spring)) * wide - wide;
  float torn = soi_fbm_23e5ab(vec2(p.x * 2.3 + u_seed, p.y * 2.3 - u_time * 0.35));
  return edge + (torn - 0.5) * 0.30 * wide;
}

// One sheet of the dark, `depth` half-widths behind the gate.
float murk(vec2 p, vec2 slant, float depth) {
  vec2 from_eye = p + slant * depth - vec2(0.0, 1.0);
  float away = length(from_eye);
  vec2 drawn = turned(from_eye, u_time * (0.30 + 0.12 * depth) + 2.6 / (away + 0.35));
  float cloud = soi_fbm_23e5ab(drawn * (1.7 + depth) + u_seed * 3.1);
  return cloud * smoothstep(0.10, 0.75, away);
}

vec3 the_other_side(vec2 p, vec2 slant, float inside) {
  float near = murk(p, slant, 0.35);
  float far = murk(p, slant, 1.30);
  vec3 color = vec3(0.004, 0.006, 0.016);
  color += vec3(0.020, 0.070, 0.260) * smoothstep(0.30, 0.80, far);
  color += vec3(0.060, 0.220, 0.800) * pow(smoothstep(0.38, 0.86, near), 2.0);
  color += vec3(0.300, 0.700, 1.700) *
           pow(smoothstep(0.55, 0.92, near * 0.6 + far * 0.6), 3.0);
  // The fire of the rim shines some way in.
  return color + vec3(0.04, 0.20, 0.72) * exp(-8.0 * inside);
}

void main() {
  if (u_openness <= 0.001) {
    discard;
  }
  float edge = outside_arch(v_place);

  vec3 ray = normalize(v_world_pos - u_camera_pos);
  vec3 through = normalize(cross(u_along, vec3(0.0, 1.0, 0.0)));
  float head_on = max(abs(dot(ray, through)), 0.22);
  vec2 slant = vec2(dot(ray, u_along), ray.y) / head_on;

  float body = 1.0 - smoothstep(-0.05, 0.02, edge);
  vec3 color = the_other_side(v_place, slant, max(-edge, 0.0)) * body;
  float cover = body;

  // Flames stand on the rim and lick outwards and up. Nothing burns past the pane it is
  // painted on.
  float licks = soi_fbm_23e5ab(
      vec2(v_place.x * 3.1 + u_seed * 7.0, v_place.y * 2.4 - u_time * 1.7));
  float tears =
      soi_fbm_23e5ab(vec2(v_place.x * 7.0 - u_seed, v_place.y * 5.5 - u_time * 2.9));
  float pane = 1.0 - smoothstep(2.45, 2.95, v_place.y);
  float reach = 0.03 + 0.66 * licks * licks + 0.18 * tears * tears;
  float flame = (1.0 - smoothstep(reach * 0.15, reach, edge)) *
                smoothstep(-0.09, 0.0, edge) * pane;
  float heat =
      clamp(0.74 - 0.62 * max(edge, 0.0) / reach + 0.55 * (tears - 0.5), 0.16, 0.92);
  // A gate that is only a slit burns white.
  float strain = 1.0 - smoothstep(0.25, 0.85, u_openness);
  heat = min(heat + 0.22 * strain, 1.0);
  color = mix(color, fire_ramp(heat, k_soul) * 0.62, flame);
  cover = max(cover, flame * 0.88);

  // The air round it glows.
  float air = exp(-3.4 * max(edge, 0.0)) * (1.0 - body) *
              (1.0 - smoothstep(1.0, 1.75, abs(v_place.x))) * pane;
  color += vec3(0.030, 0.130, 0.480) * air * (0.75 + 0.5 * licks);

  // It has no straight sill: the ground mist eats into the foot of it.
  float mist = 0.03 + 0.26 * licks;
  float foot = smoothstep(mist - 0.10, mist + 0.08, v_place.y);
  float come = smoothstep(0.0, 0.10, u_openness);
  frag_color = vec4(color, cover) * foot * come;
}
