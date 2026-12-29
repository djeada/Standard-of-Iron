#version 330 core
#include "quality.glsl"

in vec2 v_uv;

uniform sampler2D u_depth;
uniform vec2 u_depth_range;
uniform vec2 u_texel;
uniform mat4 u_inverse_view_proj;
uniform vec3 u_camera_position;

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

float linear_depth(float raw) {
  float ndc = raw * 2.0 - 1.0;
  return (2.0 * u_depth_range.x * u_depth_range.y) /
         (u_depth_range.y + u_depth_range.x -
          ndc * (u_depth_range.y - u_depth_range.x));
}

vec3 place_at(vec2 uv, float raw) {
  vec4 world = u_inverse_view_proj * vec4(uv * 2.0 - 1.0, raw * 2.0 - 1.0, 1.0);
  return world.xyz / world.w;
}

vec3 place_at(vec2 uv) {
  return place_at(uv, textureLod(u_depth, uv, 0.0).r);
}

// The nearer neighbour on each side lies on the same surface. Taking the farther one
// would draw a rim around everything that stands before something else.
vec3 along(vec3 here, vec2 offset) {
  vec3 ahead = place_at(v_uv + offset) - here;
  vec3 behind = here - place_at(v_uv - offset);
  return dot(ahead, ahead) < dot(behind, behind) ? ahead : behind;
}

void main() {
  float raw = textureLod(u_depth, v_uv, 0.0).r;
  float depth = linear_depth(raw);
  if (depth >= u_depth_range.y * k_sky_share) {
    frag_color = vec4(1.0);
    return;
  }
  vec3 here = place_at(v_uv, raw);
  vec3 dx = along(here, vec2(u_texel.x, 0.0));
  vec3 dy = along(here, vec2(0.0, u_texel.y));
  vec3 normal = cross(dx, dy);
  normal *= inversesqrt(max(dot(normal, normal), 1e-18));
  vec3 to_camera = u_camera_position - here;
  float away = max(length(to_camera), 1e-3);
  if (dot(normal, to_camera) < 0.0) {
    normal = -normal;
  }

  float reach = clamp(away * k_reach_per_metre, k_reach_min, k_reach_max);
  // How large one metre at this depth is, measured along the picture.
  float metre = length(u_inverse_view_proj[1].xyz) * depth;
  float span = 0.5 * reach / max(metre, 1e-5);
  float aspect = u_texel.x / u_texel.y;

  float noise =
      fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
  float stagger = fract(noise * 7.137 + 0.5);
  float covered = 0.0;
  for (int turn = 0; turn < k_directions; ++turn) {
    float angle = (float(turn) + noise) * 3.14159265 / float(k_directions);
    vec2 heading = vec2(cos(angle) * aspect, sin(angle)) * span;
    vec2 highest = vec2(0.0);
    for (int stride = 0; stride < k_steps; ++stride) {
      float share = (float(stride) + 0.35 + 0.65 * stagger) / float(k_steps);
      vec2 offset = heading * share * share;
      offset += normalize(heading) * u_texel.y;
      vec3 ahead = place_at(v_uv + offset) - here;
      vec3 behind = place_at(v_uv - offset) - here;
      vec2 lengths = vec2(length(ahead), length(behind));
      vec2 rise =
          vec2(dot(ahead, normal), dot(behind, normal)) / max(lengths, vec2(1e-4));
      vec2 near = 1.0 - smoothstep(vec2(0.25 * reach), vec2(reach), lengths);
      highest = max(highest, (rise - k_level_bias) * near);
    }
    covered += highest.x + highest.y;
  }
  covered /= float(2 * k_directions);
  frag_color = vec4(vec3(1.0 - clamp(covered, 0.0, 1.0)), 1.0);
}
