#include "environment_lighting.glsl"
#include "noise.glsl"

const float k_sky_zenith_gain = 1.06;
const float k_sky_horizon_lift = 1.22;
const vec3 k_sky_zenith_deepen = vec3(0.47, 0.73, 1.00);
const float k_sky_horizon_blend = 2.35;
const float k_sky_band_scale = 0.91;
const float k_sky_cloud_plane_lift = 0.12;
const float k_sky_band_softness = 0.19;
const float k_sky_cloud_floor = 0.425;
const float k_sky_sun_tightness = 220.0;
const float k_sky_sun_halo = 10.0;
const vec3 k_sky_cloud_color = vec3(1.02, 1.00, 0.97);
const float k_sky_sun_disc_cos = 0.99952;
const float k_sky_sun_disc_soft = 0.00011;
const float k_sky_sun_disc_gain = 3.8;
const float k_sky_dusk_band_gain = 0.85;
const float k_sky_dusk_band_reach = 3.5;
const vec3 k_sky_dusk_band_tone = vec3(1.20, 0.72, 0.42);
const float k_sky_moon_disc_cos = 0.99955;
const float k_sky_moon_disc_soft = 0.000065;
const vec3 k_sky_moon_color = vec3(0.92, 0.95, 1.05);
const float k_sky_moon_gain = 2.2;
const float k_sky_moon_halo = 14.0;
const float k_sky_star_density = 0.985;
const float k_sky_star_gain = 0.55;
const float k_sky_star_scale = 260.0;

float sky_azimuth_toward_sun(vec3 ray, vec3 sun_direction) {
  vec2 sun_flat = normalize(sun_direction.xz + vec2(1e-4, 0.0));
  vec2 ray_flat = normalize(ray.xz + vec2(1e-4, 0.0));
  return clamp(dot(ray_flat, sun_flat) * 0.5 + 0.5, 0.0, 1.0);
}

vec3 sky_horizon_color() {
  return environment_horizon_haze() * k_sky_horizon_lift;
}

vec3 sky_distant_land(vec3 horizon, float below) {
  vec3 land = horizon * 0.58 + environment_ground_bounce_color() * 0.62;
  return mix(horizon, land, smoothstep(0.0, 0.20, below));
}

vec3 sky_gradient(vec3 ray) {
  float upward = clamp(ray.y, 0.0, 1.0);
  float gradient = pow(upward, 1.0 / k_sky_horizon_blend);

  vec3 horizon = sky_horizon_color();
  horizon *= mix(vec3(1.0), vec3(1.13, 1.04, 0.97), environment_clear_daylight());
  vec3 zenith = environment_sky_color() * k_sky_zenith_gain * k_sky_zenith_deepen;
  vec3 sky = mix(horizon, zenith, gradient);
  if (ray.y < 0.0) {
    sky = sky_distant_land(horizon, -ray.y);
  }

  float low_sun = environment_low_sun_amount();
  float toward_sun_azimuth =
      sky_azimuth_toward_sun(ray, environment_primary_direction());
  float band_height = exp(-upward * k_sky_dusk_band_reach);
  float dusk_band = low_sun * band_height * pow(toward_sun_azimuth, 2.5);
  return mix(sky,
             environment_primary_color() * k_sky_dusk_band_tone *
                 max(environment_primary_intensity(), 0.35),
             dusk_band * k_sky_dusk_band_gain);
}

// Keep the distant land and the water reflection matched at the horizon.
// Higher up, a longer path through the air separates the amber afterglow
// from the cooler sky above it. Let overcast light flatten that gradient.
vec3 sky_dome(vec3 ray) {
  vec3 sky = sky_gradient(ray);
  float clear = 1.0 - clamp(environment_cloud_cover(), 0.0, 1.0);
  float low = environment_low_sun_amount();
  float night = environment_night_amount();
  float amber = sky_azimuth_toward_sun(ray, environment_primary_direction());
  float altitude = smoothstep(0.0, 0.48, ray.y);
  float band = smoothstep(0.0, 0.08, ray.y) * (1.0 - smoothstep(0.08, 0.36, ray.y));
  vec3 upper = mix(vec3(0.65, 0.83, 1.0), vec3(0.32, 0.54, 0.91), low);
  upper = mix(upper, vec3(0.30, 0.39, 0.62), night);
  sky *= mix(vec3(1.0), upper, altitude * (0.25 + 0.75 * clear));
  vec3 glow = environment_primary_color() * vec3(1.12, 0.84, 0.50);
  return sky + glow * (low * clear * band * amber * amber * 0.42);
}

vec3 sky_cloud_tint(vec3 ray) {
  float low_sun = environment_low_sun_amount();
  float toward_sun_azimuth =
      sky_azimuth_toward_sun(ray, environment_primary_direction());
  vec3 cloud_lit = sky_horizon_color() * k_sky_cloud_color;
  return mix(cloud_lit,
             cloud_lit * k_sky_dusk_band_tone,
             low_sun * pow(toward_sun_azimuth, 1.5) * 0.7);
}

vec3 sky_stars(vec3 ray, float night) {
  float footprint = k_sky_star_scale * max(length(dFdx(ray)), length(dFdy(ray)));
  if (night <= 0.0 || ray.y <= 0.02) {
    return vec3(0.0);
  }
  vec3 cell = floor(ray * k_sky_star_scale);
  float seed = soi_hash13_a1b3c9(cell);
  float star = smoothstep(k_sky_star_density, 1.0, seed);
  vec3 within = fract(ray * k_sky_star_scale) - 0.5;
  // Broaden the point spread while keeping each star inside its own cell.
  // Conserve its integrated light until even the cell is subpixel.
  float radius = min(0.5, sqrt(0.32 * 0.32 + 0.5 * footprint * footprint));
  float point = 1.0 - smoothstep(0.0, radius, length(within));
  point *= (0.32 * 0.32) / (radius * radius) * (1.0 - smoothstep(0.55, 1.0, footprint));
  float twinkle = 0.7 + 0.3 * soi_hash13_a1b3c9(cell + 17.0);
  float horizon_fade = smoothstep(0.02, 0.30, ray.y);
  return vec3(star * point * twinkle * k_sky_star_gain * night * horizon_fade);
}

vec3 sky_celestial(vec3 ray, float cloud_occlusion) {
  vec3 sun_direction = environment_primary_direction();
  vec3 sun_color = environment_primary_color() * environment_primary_intensity();
  float moonlit = environment_night_amount();
  float low_sun = environment_low_sun_amount();
  float toward_sun = clamp(dot(ray, sun_direction), 0.0, 1.0);

  // Measure the angular width in pixels before testing disc coverage.
  // The halo is broad, while the actual rim stays legible at any zoom.
  float edge = 0.5 * fwidth(toward_sun);
  float sun_edge = max(k_sky_sun_disc_soft, edge);
  float moon_edge = max(k_sky_moon_disc_soft, edge);
  float sun_disc = smoothstep(
      k_sky_sun_disc_cos - sun_edge, k_sky_sun_disc_cos + sun_edge, toward_sun);
  float moon_disc = smoothstep(
      k_sky_moon_disc_cos - moon_edge, k_sky_moon_disc_cos + moon_edge, toward_sun);
  float haze = pow(toward_sun, k_sky_sun_halo) * (0.065 + 0.095 * low_sun);
  float aureole = pow(toward_sun, k_sky_sun_tightness) * 0.43;
  vec3 core =
      mix(sun_color, vec3(max(sun_color.r, max(sun_color.g, sun_color.b))), 0.25);
  vec3 light =
      (sun_color * (haze + aureole) + core * (sun_disc * k_sky_sun_disc_gain)) *
      (1.0 - moonlit);
  float moon_halo = pow(toward_sun, k_sky_moon_halo);
  light +=
      k_sky_moon_color * (moon_disc * k_sky_moon_gain + moon_halo * 0.10) * moonlit;
  light += sky_stars(ray, moonlit) * (1.0 - cloud_occlusion);
  return light;
}
