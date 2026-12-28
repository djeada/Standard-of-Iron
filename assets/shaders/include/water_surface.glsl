// All water takes its waves, its light and its sky from here: rivers and lakes, and
// what stands in the basins of a town.
#include "environment_lighting.glsl"
#include "noise.glsl"
#include "sky_common.glsl"

const float k_water_pi = 3.14159265359;
const float k_water_f0 = 0.020;
const vec3 k_water_foam = vec3(0.76, 0.86, 0.84);

#if SOI_QUALITY_TIER >= SOI_TIER_ULTRA
#define SOI_WATER_OCTAVES 5
#elif SOI_QUALITY_TIER >= SOI_TIER_HIGH
#define SOI_WATER_OCTAVES 4
#elif SOI_QUALITY_TIER >= SOI_TIER_MEDIUM
#define SOI_WATER_OCTAVES 3
#else
#define SOI_WATER_OCTAVES 2
#endif

mat2 water_turn(float angle) {
  float c = cos(angle);
  float s = sin(angle);
  return mat2(c, -s, s, c);
}

float water_noise(vec2 point) {
  float result = 0.0;
  float amplitude = 0.52;
  mat2 octave_rotation = mat2(0.80, -0.60, 0.60, 0.80);
  for (int octave = 0; octave < SOI_WATER_OCTAVES; ++octave) {
    result += soi_value_noise_e2c097(point) * amplitude;
    point = octave_rotation * point * 2.03 + vec2(7.1, -3.8);
    amplitude *= 0.48;
  }
  return result;
}

// `drift` is how far the current has carried the waves by now.
float water_height(vec2 point, vec2 flow_dir, float drift) {
  vec2 flow = flow_dir * drift;
  vec2 counter_flow = vec2(-flow_dir.y, flow_dir.x) * drift * 0.62;
  vec2 warp =
      vec2(water_noise(point * 0.55 - flow), water_noise(point * 0.55 + counter_flow));
  vec2 warped = point + (warp - 0.5) * 0.72;
  float height = (water_noise(warped * 1.35 - flow * 1.4) - 0.5) * 0.58;
  height +=
      (water_noise(water_turn(1.17) * warped * 2.65 + counter_flow * 1.7) - 0.5) * 0.29;
  height += (water_noise(water_turn(2.35) * warped * 5.3 - flow * 2.2) - 0.5) * 0.13;
  return height;
}

void water_waves(vec2 point,
                 vec2 flow_dir,
                 float drift,
                 out float height,
                 out vec2 gradient,
                 out float lap) {
  float step_size = max(0.003, length(fwidth(point)) * 0.42);
  vec2 dx = vec2(step_size, 0.0);
  vec2 dz = vec2(0.0, step_size);
  float center = water_height(point, flow_dir, drift);
  float left = water_height(point - dx, flow_dir, drift);
  float right = water_height(point + dx, flow_dir, drift);
  float down = water_height(point - dz, flow_dir, drift);
  float up = water_height(point + dz, flow_dir, drift);
  gradient = vec2(right - left, up - down) / (2.0 * step_size);
  lap = (left + right + down + up - 4.0 * center) /
        max(step_size * step_size * 2.0, 1e-5);
  height = center;
}

// How much of the waves is lost between the pixels.
float water_unresolved(vec2 point) {
  float footprint = max(length(dFdx(point)), length(dFdy(point)));
  return smoothstep(0.035, 0.20, footprint);
}

float water_fresnel(float cosine) {
  return k_water_f0 + (1.0 - k_water_f0) * pow(1.0 - clamp(cosine, 0.0, 1.0), 5.0);
}

float water_glint(
    vec3 normal, vec3 view_dir, vec3 light_dir, float roughness, float f0) {
  vec3 half_dir = soi_specular_half(light_dir, view_dir);
  float ndv = max(dot(normal, view_dir), 0.001);
  float ndl = max(dot(normal, light_dir), 0.001);
  float ndh = max(dot(normal, half_dir), 0.0);
  float vdh = max(dot(view_dir, half_dir), 0.0);
  float alpha = max(roughness * roughness, 0.002);
  float alpha2 = alpha * alpha;
  float denominator = ndh * ndh * (alpha2 - 1.0) + 1.0;
  float distribution = alpha2 / max(k_water_pi * denominator * denominator, 0.001);
  float k = (alpha + 1.0) * (alpha + 1.0) / 8.0;
  float geometry_v = ndv / (ndv * (1.0 - k) + k);
  float geometry_l = ndl / (ndl * (1.0 - k) + k);
  float fresnel = f0 + (1.0 - f0) * pow(1.0 - clamp(vdh, 0.0, 1.0), 5.0);
  return distribution * geometry_v * geometry_l * fresnel / max(4.0 * ndv * ndl, 0.001);
}

vec3 water_shallow_color(float snow) {
  return mix(vec3(0.095, 0.255, 0.240), vec3(0.115, 0.285, 0.310), snow);
}

vec3 water_deep_color(float snow) {
  return mix(vec3(0.046, 0.158, 0.165), vec3(0.050, 0.160, 0.210), snow);
}

vec3 water_sunlight() {
  return environment_primary_color() * environment_primary_intensity();
}

vec3 water_lighting(vec3 normal) {
  float ndl = max(dot(normal, environment_primary_direction()), 0.0);
  return (environment_ambient_light(normal) + water_sunlight() * (ndl * 0.62 + 0.20)) *
         environment_exposure();
}

// What lies in and under the water, with the sky and the sun on top of it.
vec3 water_surface_color(
    vec3 body, vec3 normal, vec3 view_dir, float slope, float unresolved, float calm) {
  vec3 reflection = sky_gradient(reflect(-view_dir, normal)) * environment_exposure();
  float fresnel = water_fresnel(max(dot(normal, view_dir), 0.0));
  vec3 color = mix(body * water_lighting(normal),
                   reflection,
                   0.035 + fresnel * mix(0.46, 0.61, calm));
  float roughness = mix(0.34, 0.46, clamp(slope * 1.5, 0.0, 1.0));
  roughness = mix(roughness, 0.51, unresolved);
  float specular = water_glint(
      normal, view_dir, environment_primary_direction(), roughness, k_water_f0);
  return color + water_sunlight() * environment_exposure() * min(specular, 0.42) * 0.19;
}
