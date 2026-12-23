#ifndef SOI_LOCAL_LIGHT_GAIN
#define SOI_LOCAL_LIGHT_GAIN 1.0
#endif

const int SOI_MAX_LOCAL_LIGHTS = 16;
#if defined(SOI_QUALITY_TIER) && SOI_QUALITY_TIER <= 0
const int SOI_LOCAL_LIGHT_BUDGET = 4;
#else
const int SOI_LOCAL_LIGHT_BUDGET = SOI_MAX_LOCAL_LIGHTS;
#endif

layout(std140) uniform LocalLighting {
  vec4 u_local_position_radius[SOI_MAX_LOCAL_LIGHTS];
  vec4 u_local_color_intensity[SOI_MAX_LOCAL_LIGHTS];
  vec4 u_local_light_meta;
};

uniform int u_local_light_mask;
uniform int u_has_local_light_mask;

bool soi_local_light_active(int index) {
  if (u_has_local_light_mask == 0) {
    return true;
  }
  return (u_local_light_mask & (1 << index)) != 0;
}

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

vec3 local_lighting(vec3 world_position, vec3 normal) {
  vec3 result = vec3(0.0);
  int count = clamp(int(u_local_light_meta.x + 0.5), 0, SOI_LOCAL_LIGHT_BUDGET);
  for (int i = 0; i < SOI_MAX_LOCAL_LIGHTS; ++i) {
    if (i >= count) {
      break;
    }
    if (!soi_local_light_active(i)) {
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
  int count = clamp(int(u_local_light_meta.x + 0.5), 0, SOI_LOCAL_LIGHT_BUDGET);
  for (int i = 0; i < SOI_MAX_LOCAL_LIGHTS; ++i) {
    if (i >= count) {
      break;
    }
    if (!soi_local_light_active(i)) {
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
    vec3 half_vector = normalize(direction + view_dir);
    float facing = step(0.0, dot(normal, direction));
    float glint = pow(max(dot(normal, half_vector), 0.0), k_soi_local_specular_power);
    result += u_local_color_intensity[i].rgb *
              (u_local_color_intensity[i].w * falloff * glint * facing * gloss *
               k_soi_local_specular_gain);
  }
  return result;
}
