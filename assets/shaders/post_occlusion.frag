#version 330 core
#include "frame_data.glsl"
#include "quality.glsl"

uniform sampler2D u_distance;
uniform float u_far_plane;
// Where the lowest pixel on the left lies beside the middle of the picture, and how far
// apart the pixels are: one metre into the picture, or anywhere if it is a flat view.
uniform vec3 u_corner;
uniform vec3 u_right;
uniform vec3 u_up;
// One metre into the picture.
uniform vec3 u_forward;

out vec4 frag_color;

#if SOI_QUALITY_TIER >= SOI_TIER_ULTRA
const int k_directions = 4;
const int k_steps = 5;
#elif SOI_QUALITY_TIER >= SOI_TIER_HIGH
const int k_directions = 3;
const int k_steps = 5;
#else
const int k_directions = 3;
const int k_steps = 3;
#endif

// The reach grows with the distance of the camera, so that a street seen from above
// and a doorway seen from the saddle are both shaded over the same part of the screen.
const float k_reach_per_metre = 0.050;
const float k_reach_min = 0.60;
const float k_reach_max = 7.0;
const float k_level_bias = 0.10;
const float k_sky_share = 0.999;

float distance_at(ivec2 pixel) {
  ivec2 last = textureSize(u_distance, 0) - 1;
  return texelFetch(u_distance, clamp(pixel, ivec2(0), last), 0).r;
}

// How many times wider than one metre in the picture is at this distance.
float widening(float away) {
  return soi_perspective() ? away : 1.0;
}

// Seen from the camera, so that nothing is lost far out on a large map.
vec3 place_at(ivec2 pixel) {
  float away = distance_at(pixel);
  vec3 aside = u_corner + u_right * float(pixel.x) + u_up * float(pixel.y);
  return aside * widening(away) + u_forward * away;
}

// The nearer neighbour on each side lies on the same surface. Taking the farther one
// would draw a rim around everything that stands before something else.
vec3 along(vec3 here, ivec2 pixel, ivec2 offset) {
  vec3 ahead = place_at(pixel + offset) - here;
  vec3 behind = here - place_at(pixel - offset);
  return dot(ahead, ahead) < dot(behind, behind) ? ahead : behind;
}

// Gives the light that is left, and with it the distance, by which the shade is kept
// from running over an edge.
void main() {
  ivec2 pixel = ivec2(gl_FragCoord.xy);
  float away = distance_at(pixel);
  if (away >= u_far_plane * k_sky_share) {
    frag_color = vec4(1.0, away, 0.0, 1.0);
    return;
  }
  vec3 here = place_at(pixel);
  vec3 normal = cross(along(here, pixel, ivec2(1, 0)), along(here, pixel, ivec2(0, 1)));
  normal *= inversesqrt(max(dot(normal, normal), 1e-18));
  if (dot(normal, here) > 0.0) {
    normal = -normal;
  }

  float reach = clamp(length(here) * k_reach_per_metre, k_reach_min, k_reach_max);
  float reach_in_pixels = reach / max(length(u_up) * widening(away), 1e-5);

  float noise =
      fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
  float stagger = fract(noise * 7.137 + 0.5);
  float covered = 0.0;
  for (int turn = 0; turn < k_directions; ++turn) {
    float angle = (float(turn) + noise) * 3.14159265 / float(k_directions);
    vec2 heading = vec2(cos(angle), sin(angle));
    vec2 highest = vec2(0.0);
    for (int stride = 0; stride < k_steps; ++stride) {
      float share = (float(stride) + 0.35 + 0.65 * stagger) / float(k_steps);
      ivec2 offset =
          ivec2(floor(heading * (1.0 + reach_in_pixels * share * share) + 0.5));
      vec3 ahead = place_at(pixel + offset) - here;
      vec3 behind = place_at(pixel - offset) - here;
      vec2 lengths = vec2(length(ahead), length(behind));
      vec2 rise =
          vec2(dot(ahead, normal), dot(behind, normal)) / max(lengths, vec2(1e-4));
      vec2 near = 1.0 - smoothstep(vec2(0.25 * reach), vec2(reach), lengths);
      highest = max(highest, (rise - k_level_bias) * near);
    }
    covered += highest.x + highest.y;
  }
  covered /= float(2 * k_directions);
  frag_color = vec4(1.0 - clamp(covered, 0.0, 1.0), away, 0.0, 1.0);
}
