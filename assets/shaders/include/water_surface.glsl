// All water takes its waves, its light and its sky from here: rivers and lakes, and
// what stands in the basins of a town.
#include "environment_lighting.glsl"
#include "noise.glsl"
#include "sky_common.glsl"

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

// Differentiate quintic value noise directly. The four corners give us
// height, both slopes and curvature without four more displaced evaluations.
vec4 water_profile(vec2 point) {
  vec2 cell = floor(point);
  vec2 f = fract(point);
  vec2 w = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
  vec2 t = f * (1.0 - f);
  vec2 slope = 30.0 * t * t;
  vec2 curvature = 60.0 * t * (1.0 - 2.0 * f);
  float a = soi_hash21_d64971(cell);
  float b = soi_hash21_d64971(cell + vec2(1.0, 0.0));
  float c = soi_hash21_d64971(cell + vec2(0.0, 1.0));
  float d = soi_hash21_d64971(cell + vec2(1.0, 1.0));
  vec2 delta = vec2(mix(b - a, d - c, w.y), mix(c - a, d - b, w.x));
  float height = mix(mix(a, b, w.x), mix(c, d, w.x), w.y) - 0.5;
  return vec4(height, delta * slope, dot(delta, curvature));
}

// Each octave's slopes live in its own rotated grid. Bring them back to
// water coordinates and filter out waves smaller than the projected pixel.
vec4 water_swell(vec2 point, mat2 basis, float footprint) {
  const mat2 turn = mat2(0.80, -0.60, 0.60, 0.80) * 2.03;
  float amplitude = 0.59;
  vec4 result = vec4(0.0);
  for (int octave = 0; octave < SOI_WATER_OCTAVES; ++octave) {
    float scale = length(basis[0]);
    float weight = 1.0 - smoothstep(0.16, 0.68, scale * footprint);
    vec4 wave = water_profile(point);
    wave.yz = transpose(basis) * wave.yz;
    wave.w *= scale * scale;
    result += wave * (amplitude * weight);
    point = turn * point + vec2(7.1, -3.8);
    basis = turn * basis;
    amplitude *= 0.41;
  }
  return result;
}

// A river estimates its direction from screen derivatives. Integrating even
// tiny errors over the whole match turns reflections into static. Crossfade
// overlapping waves, each travelling only a short way with the local flow.
vec4 water_current(vec2 point, mat2 basis, vec2 flow, float cycle, float footprint) {
  float phase = fract(cycle);
  vec2 seed = vec2(3.13, -5.71);
  vec2 start = basis * point + seed * mod(floor(cycle), 64.0);
  vec2 end = basis * point + seed * mod(floor(cycle) + 1.0, 64.0);
  vec4 a = water_swell(start - flow * phase, basis, footprint);
  vec4 b = water_swell(end + flow * (1.0 - phase), basis, footprint);
  float blend = smoothstep(0.0, 1.0, phase);
  return mix(a, b, blend) / length(vec2(1.0 - blend, blend));
}

void water_waves(vec2 point,
                 vec2 flow_dir,
                 float drift,
                 out float height,
                 out vec2 gradient,
                 out float lap) {
  float footprint = max(length(dFdx(point)), length(dFdy(point)));
  vec2 wind = k_wind_direction * drift;
  vec2 warp = vec2(water_noise(point * 0.55 - wind),
                   water_noise(point * 0.55 + vec2(-wind.y, wind.x) * 0.62));
  vec2 warped = point + (warp - 0.5) * 0.72;
  float cycle = drift * 2.0;
  vec2 cross_flow = vec2(-flow_dir.y, flow_dir.x);
  vec4 swell =
      water_current(warped, mat2(1.35), flow_dir * 0.70, cycle, footprint) * 0.58;
  swell += water_current(warped,
                         water_turn(1.17) * 2.65,
                         -cross_flow * 0.53,
                         cycle + 0.33,
                         footprint) *
           0.29;
  swell +=
      water_current(
          warped, water_turn(2.35) * 5.3, flow_dir * 1.1, cycle + 0.67, footprint) *
      0.13;
  height = swell.x;
  gradient = swell.yz;
  lap = swell.w * 0.5;
}

// How much of the waves is lost between the pixels.
float water_unresolved(vec2 point) {
  float footprint = max(length(dFdx(point)), length(dFdy(point)));
  return smoothstep(0.035, 0.20, footprint);
}

vec3 water_shallow_color(float snow) {
  return mix(vec3(0.122, 0.325, 0.276), vec3(0.141, 0.335, 0.350), snow);
}

vec3 water_deep_color(float snow) {
  return mix(vec3(0.043, 0.142, 0.177), vec3(0.050, 0.155, 0.210), snow);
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
  // Spread the narrow horizon over the rough water. A reflection crossing
  // the sky gradient or a wave turning away should not flash at grazing angles.
  vec3 ray = reflect(-view_dir, normal);
  ray.y *= smoothstep(0.0, mix(0.08, 0.19, unresolved), abs(ray.y));
  vec3 reflection = sky_gradient(ray) * environment_exposure();
  float facing = dot(normal, view_dir);
  float fresnel =
      soi_fresnel(0.5 * (facing + sqrt(facing * facing + 0.0064)), k_water_f0);
  vec3 color = mix(body * water_lighting(normal),
                   reflection,
                   0.035 + fresnel * mix(0.46, 0.61, calm));
  float roughness = mix(0.34, 0.46, clamp(slope * 1.5, 0.0, 1.0));
  roughness = mix(roughness, 0.51, unresolved);
  float specular = soi_wet_highlight(
      normal, view_dir, environment_primary_direction(), roughness, k_water_f0);
  return color + water_sunlight() * environment_exposure() * specular *
                     mix(0.46, 0.68, smoothstep(0.25, 0.78, facing));
}
