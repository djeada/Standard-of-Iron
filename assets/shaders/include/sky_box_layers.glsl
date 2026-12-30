// What the two layers of cloud in the commander's sky have in common: the wispy cirrus
// of sky_box.frag and the heaps of sky_box_clouds.frag.
#include "sky_common.glsl"

uniform float u_sky_box_time;

// How finely the fields of both are drawn.
#if SOI_QUALITY_TIER >= SOI_TIER_HIGH
#define SOI_SKY_BOX_FIELD_OCTAVES 4
#else
#define SOI_SKY_BOX_FIELD_OCTAVES 3
#endif

const float k_box_planet_radius = 42000.0;
const float k_box_min_upward = 0.002;
const float k_box_horizon_fade_start = 0.004;
const float k_box_horizon_fade_end = 0.040;
const vec2 k_box_wind = -11.88 * k_wind_direction;
const float k_box_coverage_gain = 0.50;
const float k_box_haze_density = 0.000088;
const float k_box_haze_weather = 6.5;
const float k_box_haze_strength = 0.86;

float sky_box_fbm2(vec2 point, int octaves) {
  float value = 0.0;
  float amplitude = 0.5;
  float total = 0.0;
  for (int octave = 0; octave < octaves; ++octave) {
    value += amplitude * soi_noise2(point);
    total += amplitude;
    point = point * 2.07 + vec2(19.7, 11.3);
    amplitude *= 0.5;
  }
  return value / max(total, 1e-4);
}

float sky_box_layer_distance(float upward, float altitude) {
  float along = k_box_planet_radius * upward;
  return sqrt((along * along) + (2.0 * k_box_planet_radius * altitude) +
              (altitude * altitude)) -
         along;
}

float sky_box_haze(float distance_travelled) {
  float density = k_box_haze_density +
                  (environment_fog_density() * k_box_haze_density * k_box_haze_weather);
  return (1.0 - exp(-max(distance_travelled, 0.0) * density)) * k_box_haze_strength;
}
