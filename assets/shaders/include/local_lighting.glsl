#ifndef SOI_LOCAL_LIGHT_GAIN
#define SOI_LOCAL_LIGHT_GAIN 1.0
#endif

const int SOI_MAX_LOCAL_LIGHTS = 16;
// The ground round the lights is divided into this many squares each way.
const int SOI_LIGHT_SQUARES = 32;
const int SOI_LIGHT_SQUARE_WORDS = 128;

// Render::LocalLightingBlock is what fills it.
layout(std140) uniform LocalLighting {
  vec4 u_local_position_radius[SOI_MAX_LOCAL_LIGHTS];
  vec4 u_local_color_intensity[SOI_MAX_LOCAL_LIGHTS];
  // Where the squares begin in x and z, how many there are to a metre, and how many
  // lights there are.
  vec4 u_local_light_squares;
  // Which of the lights reach into each square, 16 bits for every one.
  uvec4 u_local_lights_near[SOI_LIGHT_SQUARE_WORDS];
};

const float k_soi_local_wrap = 0.35;
const float k_soi_local_specular_power = 22.0;
const float k_soi_local_specular_gain = 0.28;

float soi_local_falloff(float distance_to_light, float radius) {
  float normalized = clamp(distance_to_light / radius, 0.0, 1.0);
  float window = 1.0 - normalized * normalized;
  window *= window;

  return window / (1.0 + normalized * normalized);
}

// Overlapping flames grow brighter up to a ceiling but keep the colour of fire.
vec3 soi_local_soft_ceiling(vec3 light) {
  const float knee = 0.70;
  const float headroom = 0.45;
  float peak = max(light.r, max(light.g, light.b));
  if (peak <= knee) {
    return light;
  }
  float held = knee + headroom * (1.0 - exp((knee - peak) / headroom));
  return light * (held / peak);
}

// The lights that may reach this place, a bit for each. Hardly any place has one, and
// it is much cheaper to be told so than to measure how far off all of them are.
uint soi_lights_near(vec3 world_position) {
  vec2 at = (world_position.xz - u_local_light_squares.xy) * u_local_light_squares.z;
  if (any(lessThan(at, vec2(0.0))) ||
      any(greaterThanEqual(at, vec2(SOI_LIGHT_SQUARES)))) {
    return 0U;
  }
  int square = int(at.y) * SOI_LIGHT_SQUARES + int(at.x);
  uint two_squares = u_local_lights_near[square >> 3][(square >> 1) & 3];
  return ((square & 1) == 0 ? two_squares : two_squares >> 16) & 0xFFFFU;
}

vec3 local_lighting(vec3 world_position, vec3 normal) {
  uint near = soi_lights_near(world_position);
  if (near == 0U) {
    return vec3(0.0);
  }
  vec3 result = vec3(0.0);
  for (int i = 0; near != 0U; ++i, near >>= 1) {
    if ((near & 1U) == 0U) {
      continue;
    }
    vec3 delta = u_local_position_radius[i].xyz - world_position;
    float radius = max(u_local_position_radius[i].w, 0.001);
    float distance_sq = dot(delta, delta);
    if (distance_sq >= radius * radius) {
      continue;
    }
    float distance_to_light = sqrt(distance_sq);
    vec3 direction = delta / max(distance_to_light, 0.001);
    float falloff = soi_local_falloff(distance_to_light, radius);
    float diffuse =
        clamp((dot(normal, direction) + k_soi_local_wrap) / (1.0 + k_soi_local_wrap),
              0.0,
              1.0);
    result += u_local_color_intensity[i].rgb *
              (u_local_color_intensity[i].w * falloff * diffuse);
  }
  return soi_local_soft_ceiling(result) * SOI_LOCAL_LIGHT_GAIN;
}

vec3 local_lighting_specular(vec3 world_position,
                             vec3 normal,
                             vec3 view_dir,
                             float gloss) {
  vec3 result = vec3(0.0);
#if defined(SOI_QUALITY_TIER) && SOI_QUALITY_TIER <= 0
  return result;
#endif
  uint near = soi_lights_near(world_position);
  for (int i = 0; near != 0U; ++i, near >>= 1) {
    if ((near & 1U) == 0U) {
      continue;
    }
    vec3 delta = u_local_position_radius[i].xyz - world_position;
    float radius = max(u_local_position_radius[i].w, 0.001);
    float distance_sq = dot(delta, delta);
    if (distance_sq >= radius * radius) {
      continue;
    }
    float distance_to_light = sqrt(distance_sq);
    vec3 direction = delta / max(distance_to_light, 0.001);
    float falloff = soi_local_falloff(distance_to_light, radius);
    // Fade as the light passes behind the surface or directly behind the
    // eye ray. The light may also coincide with the fragment.
    vec3 bisector = direction + view_dir;
    vec3 half_vector = bisector * inversesqrt(dot(bisector, bisector) + 0.0001);
    float facing = smoothstep(0.0, 0.10, dot(normal, direction));
    float glint = pow(max(dot(normal, half_vector), 0.0), k_soi_local_specular_power);
    result += u_local_color_intensity[i].rgb *
              (u_local_color_intensity[i].w * falloff * glint * facing * gloss *
               k_soi_local_specular_gain);
  }
  return result;
}
