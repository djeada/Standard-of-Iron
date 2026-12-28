#version 330 core
#include "sky_common.glsl"

in vec3 v_direction;

uniform float u_sky_box_blend;
uniform float u_sky_box_time;

out vec4 frag_color;

#if SOI_QUALITY_TIER >= SOI_TIER_ULTRA
#define SOI_SKY_BOX_STEPS 24
#define SOI_SKY_BOX_LIGHT_STEPS 3
#define SOI_SKY_BOX_LIGHT_STRIDE 1.0
#define SOI_SKY_BOX_FIELD_OCTAVES 4
#define SOI_SKY_BOX_DETAIL_OCTAVES 2
#define SOI_SKY_BOX_CIRRUS 1
#define SOI_SKY_BOX_SOFTEN 1.0
#elif SOI_QUALITY_TIER >= SOI_TIER_HIGH
#define SOI_SKY_BOX_STEPS 18
#define SOI_SKY_BOX_LIGHT_STEPS 2
#define SOI_SKY_BOX_LIGHT_STRIDE 1.8
#define SOI_SKY_BOX_FIELD_OCTAVES 4
#define SOI_SKY_BOX_DETAIL_OCTAVES 2
#define SOI_SKY_BOX_CIRRUS 1
#define SOI_SKY_BOX_SOFTEN 1.0
#elif SOI_QUALITY_TIER >= SOI_TIER_MEDIUM
#define SOI_SKY_BOX_STEPS 12
#define SOI_SKY_BOX_LIGHT_STEPS 2
#define SOI_SKY_BOX_LIGHT_STRIDE 1.8
#define SOI_SKY_BOX_FIELD_OCTAVES 3
#define SOI_SKY_BOX_DETAIL_OCTAVES 1
#define SOI_SKY_BOX_CIRRUS 1

#define SOI_SKY_BOX_SOFTEN 1.7
#else
#define SOI_SKY_BOX_STEPS 8
#define SOI_SKY_BOX_LIGHT_STEPS 1

#define SOI_SKY_BOX_LIGHT_STRIDE 4.7
#define SOI_SKY_BOX_FIELD_OCTAVES 3
#define SOI_SKY_BOX_DETAIL_OCTAVES 1
#define SOI_SKY_BOX_CIRRUS 0
#define SOI_SKY_BOX_SOFTEN 2.2
#endif

const float k_box_planet_radius = 42000.0;
const float k_box_base_altitude = 1200.0;
const float k_box_top_altitude = 1950.0;
const float k_box_slab_span = k_box_top_altitude - k_box_base_altitude;
const float k_box_march_reach = 13000.0;
const float k_box_min_upward = 0.002;
const float k_box_horizon_fade_start = 0.004;
const float k_box_horizon_fade_end = 0.040;
const vec2 k_box_wind = -11.88 * k_wind_direction;
const float k_box_field_scale = 0.00080;
const float k_box_edge_scale = 3.7;
const float k_box_edge_weight = 0.24;
const float k_box_detail_scale = 0.0034;
const float k_box_detail_drift = 1.7;
const float k_box_coverage_floor = 0.34;
const float k_box_coverage_gain = 0.50;
const float k_box_coverage_softness = 0.085;
const float k_box_billow_gain = 3.4;
const float k_box_top_minimum = 0.30;
const float k_box_base_round = 0.20;
const float k_box_shoulder = 0.52;
const float k_box_erosion = 0.74;
const float k_box_erosion_floor = 0.55;
const float k_box_density_gain = 2.10;
const float k_box_extinction = 0.0072;
const float k_box_light_step = 55.0;
const float k_box_light_step_growth = 2.10;
const float k_box_light_extinction = 0.0045;
const float k_box_light_skip_transmittance = 0.06;
const float k_box_scatter_second = 0.55;
const float k_box_scatter_second_reach = 0.28;
const float k_box_scatter_third = 0.32;
const float k_box_scatter_third_reach = 0.07;
const float k_box_powder = 2.4;
const float k_box_powder_floor = 0.30;
const float k_box_sun_gain = 1.35;
const float k_box_ambient_gain = 0.50;
const float k_box_sun_whiten = 0.55;
const float k_box_base_shade = 0.70;
const float k_box_base_sky_tint = 0.45;
const float k_box_anisotropy_forward = 0.72;
const float k_box_anisotropy_back = 0.25;
const float k_box_phase_forward_mix = 0.62;
const float k_box_phase_weight = 0.50;
const float k_box_phase_min = 0.42;
const float k_box_phase_max = 1.90;
const float k_box_transmittance_cutoff = 0.02;
const float k_box_haze_density = 0.000088;
const float k_box_haze_weather = 6.5;
const float k_box_haze_strength = 0.86;
const float k_box_celestial_occlusion = 0.94;
const float k_box_cirrus_altitude = 5400.0;
const float k_box_cirrus_scale = 0.00030;
const float k_box_cirrus_stretch = 3.6;
const float k_box_cirrus_drift = 2.4;
const float k_box_cirrus_coverage = 0.425;
const float k_box_cirrus_softness = 0.26;
const float k_box_cirrus_opacity = 0.40;
const float k_box_cirrus_sun_gain = 0.35;
const float k_box_dither_x = 0.06711056;
const float k_box_dither_y = 0.00583715;
const float k_box_dither_scale = 52.9829189;

float sky_box_dither(vec2 fragment) {
  float gradient = fract(k_box_dither_scale *
                         fract(dot(fragment, vec2(k_box_dither_x, k_box_dither_y))));
  // March near the centre of each interval. Small offsets break up
  // banding without turning a lit cloud edge into screen-space static.
  float spread = 0.045 * SOI_SKY_BOX_SOFTEN;
  return 0.5 + (gradient - 0.5) * spread;
}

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

float sky_box_fbm3(vec3 point, int octaves) {
  float value = 0.0;
  float amplitude = 0.5;
  float total = 0.0;
  for (int octave = 0; octave < octaves; ++octave) {
    value += amplitude * soi_noise3(point);
    total += amplitude;
    point = point * 2.11 + vec3(7.3, 13.9, 5.1);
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

float sky_box_altitude(vec3 position) {

  vec3 from_center = position + vec3(0.0, k_box_planet_radius, 0.0);
  return (dot(position, position) + 2.0 * k_box_planet_radius * position.y) /
         (length(from_center) + k_box_planet_radius);
}

float sky_box_density(vec3 position, float coverage) {
  vec2 drift = k_box_wind * u_sky_box_time;
  float height = (sky_box_altitude(position) - k_box_base_altitude) / k_box_slab_span;
  if (height <= 0.0 || height >= 1.0) {
    return 0.0;
  }

  vec2 plane = (position.xz + drift) * k_box_field_scale;
  float field = mix(sky_box_fbm2(plane, SOI_SKY_BOX_FIELD_OCTAVES),
                    sky_box_fbm2(plane * k_box_edge_scale + 31.7, 2),
                    k_box_edge_weight);

  float excess = field - (1.0 - coverage);
  // At a low viewing angle the same number of steps spans a longer
  // column of air. Soften distant edges and unresolved erosion together.
  float distant = smoothstep(1500.0, 6200.0, length(position));
  float softness = k_box_coverage_softness * SOI_SKY_BOX_SOFTEN + distant * 0.06;
  float shape = smoothstep(-softness, softness, excess);
  if (shape <= 0.0) {
    return 0.0;
  }

  float billow = clamp(excess * k_box_billow_gain, 0.0, 1.0);
  float top = mix(k_box_top_minimum, 1.0, billow);
  float profile = smoothstep(0.0, k_box_base_round * top, height) *
                  (1.0 - smoothstep(k_box_shoulder * top, top, height));
  if (profile <= 0.0) {
    return 0.0;
  }

  vec3 detail_position = position + vec3(drift.x, 0.0, drift.y) * k_box_detail_drift;
  float detail =
      sky_box_fbm3(detail_position * k_box_detail_scale, SOI_SKY_BOX_DETAIL_OCTAVES);
  float erosion = mix(detail, 0.5, 0.36 * distant) *
                  (k_box_erosion / SOI_SKY_BOX_SOFTEN) *
                  (k_box_erosion_floor + ((1.0 - k_box_erosion_floor) * height));

  float density =
      clamp((shape * profile - erosion) / max(1.0 - erosion, 1e-3), 0.0, 1.0);
  return density * k_box_density_gain * mix(1.0, 0.6, distant);
}

float sky_box_light_transmittance(vec3 position, vec3 sun_direction, float coverage) {
  float optical_depth = 0.0;
  float step_length = k_box_light_step * SOI_SKY_BOX_LIGHT_STRIDE;
  vec3 sample_position = position;
  for (int step_index = 0; step_index < SOI_SKY_BOX_LIGHT_STEPS; ++step_index) {
    sample_position += sun_direction * step_length;
    optical_depth += sky_box_density(sample_position, coverage) * step_length;
    step_length *= k_box_light_step_growth;
  }
  // Light that has scattered many times inside a cloud still comes out of it.
  // Without those softer octaves every cloud is a dark body in a bright rim.
  float depth = optical_depth * k_box_light_extinction;
  return (exp(-depth) +
          k_box_scatter_second * exp(-depth * k_box_scatter_second_reach) +
          k_box_scatter_third * exp(-depth * k_box_scatter_third_reach)) /
         (1.0 + k_box_scatter_second + k_box_scatter_third);
}

float sky_box_henyey(float cos_angle, float anisotropy) {
  float squared = anisotropy * anisotropy;
  float denominator = 1.0 + squared - (2.0 * anisotropy * cos_angle);
  return (1.0 - squared) / pow(max(denominator, 1e-4), 1.5);
}

float sky_box_phase(float cos_angle) {

  float lobes = mix(sky_box_henyey(cos_angle, -k_box_anisotropy_back),
                    sky_box_henyey(cos_angle, k_box_anisotropy_forward),
                    k_box_phase_forward_mix);
  return clamp(mix(1.0, lobes, k_box_phase_weight), k_box_phase_min, k_box_phase_max);
}

float sky_box_haze(float distance_travelled) {
  float density = k_box_haze_density +
                  (environment_fog_density() * k_box_haze_density * k_box_haze_weather);
  return (1.0 - exp(-max(distance_travelled, 0.0) * density)) * k_box_haze_strength;
}

vec4 sky_box_clouds(vec3 ray, vec3 background, float dither) {
  float cloud_cover = clamp(environment_cloud_cover(), 0.0, 1.0);
  if (cloud_cover <= 0.0) {
    return vec4(0.0);
  }

  if (ray.y <= k_box_min_upward) {
    return vec4(0.0);
  }

  float near_distance = sky_box_layer_distance(ray.y, k_box_base_altitude);
  float far_distance =
      min(sky_box_layer_distance(ray.y, k_box_top_altitude), k_box_march_reach);
  if (far_distance <= near_distance) {
    return vec4(0.0);
  }

  float coverage =
      clamp(cloud_cover * k_box_coverage_gain + k_box_coverage_floor, 0.0, 1.0);
  vec3 sun_direction = environment_primary_direction();
  vec3 sun_color = environment_primary_color() * environment_primary_intensity();
  // Cloud is white: an amber sun warms it, it does not paint it yellow.
  sun_color = mix(sun_color,
                  vec3(max(sun_color.r, max(sun_color.g, sun_color.b))),
                  k_box_sun_whiten);
  float dusk = environment_low_sun_amount();
  float night = environment_night_amount();
  vec3 ambient = sky_cloud_tint(ray) * k_box_ambient_gain;
  ambient *= mix(vec3(1.0), vec3(0.68, 0.71, 0.94), dusk);
  sun_color *= mix(vec3(1.0), vec3(1.05, 0.76, 0.55), dusk);
  sun_color *= 1.0 - 0.60 * night;
  vec3 ambient_base =
      mix(ambient, environment_sky_color() * k_box_ambient_gain, k_box_base_sky_tint) *
      k_box_base_shade;
  float phase = sky_box_phase(clamp(dot(ray, sun_direction), -1.0, 1.0));

  // Spend more of the fixed budget at the visible base of the layer.
  // An arithmetic progression centred on the mean still spans exactly
  // the interval between the two intersections.
  float mean_step = (far_distance - near_distance) / float(SOI_SKY_BOX_STEPS);
  float step_delta = mean_step * 1.24 / float(SOI_SKY_BOX_STEPS);
  float step_length = mean_step - step_delta * (float(SOI_SKY_BOX_STEPS) - 1.0) * 0.5;
  float travelled = near_distance;
  float transmittance = 1.0;
  // Integrate the distance of visible scattering along with its colour.
  // A single wisp in front must not change the haze of a whole cloud.
  float weighted_distance = 0.0;
  vec3 scattered = vec3(0.0);

  for (int step_index = 0; step_index < SOI_SKY_BOX_STEPS; ++step_index) {
    float sample_distance = travelled + step_length * dither;
    vec3 position = ray * sample_distance;
    float density = sky_box_density(position, coverage);
    if (density > 0.0) {
      float sun_visibility =
          transmittance > k_box_light_skip_transmittance
              ? sky_box_light_transmittance(position, sun_direction, coverage)
              : 0.0;
      float powder = k_box_powder_floor +
                     (1.0 - k_box_powder_floor) * (1.0 - exp(-density * k_box_powder));
      float height =
          clamp((sky_box_altitude(position) - k_box_base_altitude) / k_box_slab_span,
                0.0,
                1.0);
      vec3 luminance = mix(ambient_base, ambient, height) +
                       sun_color * sun_visibility * phase * powder * k_box_sun_gain;
      float sample_transmittance = exp(-density * step_length * k_box_extinction);
      float contribution = transmittance * (1.0 - sample_transmittance);
      weighted_distance += contribution * sample_distance;
      scattered += contribution * luminance;
      transmittance *= sample_transmittance;
      if (transmittance < k_box_transmittance_cutoff) {
        break;
      }
    }
    travelled += step_length;
    step_length += step_delta;
  }

  float alpha = 1.0 - transmittance;

  float distance_to_cloud = weighted_distance / max(alpha, 1e-5);
  scattered = mix(scattered, background * alpha, sky_box_haze(distance_to_cloud));

  float horizon_fade =
      smoothstep(k_box_horizon_fade_start, k_box_horizon_fade_end, ray.y);
  // Coverage is authored from zero. Ease into the first wisps when
  // the weather changes instead of popping in the coverage floor.
  float visible = horizon_fade * smoothstep(0.0, 0.08, cloud_cover);
  return vec4(scattered * visible, alpha * visible);
}

#if SOI_SKY_BOX_CIRRUS
vec4 sky_box_cirrus(vec3 ray, vec3 background) {
  if (ray.y <= k_box_min_upward) {
    return vec4(0.0);
  }

  float distance_to_layer = sky_box_layer_distance(ray.y, k_box_cirrus_altitude);
  vec2 plane = ((ray.xz * distance_to_layer) +
                (k_box_wind * u_sky_box_time * k_box_cirrus_drift)) *
               k_box_cirrus_scale;
  plane.x /= k_box_cirrus_stretch;

  float coverage =
      clamp(environment_cloud_cover() * k_box_coverage_gain + k_box_cirrus_coverage,
            0.0,
            1.0);
  float field = sky_box_fbm2(plane, SOI_SKY_BOX_FIELD_OCTAVES);
  float veil = smoothstep(1.0 - coverage - k_box_cirrus_softness,
                          1.0 - coverage + k_box_cirrus_softness,
                          field);
  if (veil <= 0.0) {
    return vec4(0.0);
  }

  float toward_sun =
      clamp(dot(ray, environment_primary_direction()) * 0.5 + 0.5, 0.0, 1.0);
  vec3 tint = sky_cloud_tint(ray) *
              (1.0 + k_box_cirrus_sun_gain * pow(toward_sun, 4.0)) *
              max(environment_primary_intensity(), 0.35);
  float alpha = veil * k_box_cirrus_opacity *
                smoothstep(k_box_horizon_fade_start, k_box_horizon_fade_end, ray.y);
  vec3 color =
      mix(tint * alpha, background * alpha, sky_box_haze(distance_to_layer) * 0.58);
  return vec4(color, alpha);
}
#endif

void main() {
  vec3 ray = normalize(v_direction);
  vec3 background = sky_dome(ray);
  vec3 sky = background;

#if SOI_SKY_BOX_CIRRUS
  vec4 cirrus = sky_box_cirrus(ray, background);
  sky = sky * (1.0 - cirrus.a) + cirrus.rgb;
#else
  vec4 cirrus = vec4(0.0);
#endif

  float dither = sky_box_dither(gl_FragCoord.xy);
  vec4 clouds = sky_box_clouds(ray, background, dither);
  sky = sky * (1.0 - clouds.a) + clouds.rgb;

  float occlusion = clamp(clouds.a + cirrus.a * 0.5, 0.0, 1.0);
  sky += sky_celestial(ray, occlusion) * (1.0 - occlusion * k_box_celestial_occlusion);

  frag_color = vec4(sky * environment_exposure(), u_sky_box_blend);
}
