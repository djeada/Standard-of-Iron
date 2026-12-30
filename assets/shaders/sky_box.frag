#version 330 core
#include "sky_box_layers.glsl"

in vec3 v_direction;

uniform float u_sky_box_blend;
// Clouds are soft and need more work than the rest of the picture, so they come from a
// small picture of the same view, which sky_box_clouds.frag has painted.
uniform sampler2D u_clouds;
uniform vec2 u_pixel;

out vec4 frag_color;

#if SOI_QUALITY_TIER >= SOI_TIER_MEDIUM
#define SOI_SKY_BOX_CIRRUS 1
#else
#define SOI_SKY_BOX_CIRRUS 0
#endif

const float k_box_celestial_occlusion = 0.94;
const float k_box_cirrus_altitude = 5400.0;
const float k_box_cirrus_scale = 0.00030;
const float k_box_cirrus_stretch = 3.6;
const float k_box_cirrus_drift = 2.4;
const float k_box_cirrus_coverage = 0.425;
const float k_box_cirrus_softness = 0.26;
const float k_box_cirrus_opacity = 0.40;
const float k_box_cirrus_sun_gain = 0.35;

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

  vec4 clouds = vec4(0.0);
  if (ray.y > k_box_min_upward) {
    clouds = textureLod(u_clouds, gl_FragCoord.xy * u_pixel, 0.0);
  }
  sky = sky * (1.0 - clouds.a) + clouds.rgb;

  float occlusion = clamp(clouds.a + cirrus.a * 0.5, 0.0, 1.0);
  sky += sky_celestial(ray, occlusion) * (1.0 - occlusion * k_box_celestial_occlusion);

  frag_color = vec4(sky * environment_exposure(), u_sky_box_blend);
}
