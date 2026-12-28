#version 330 core
#include "environment_lighting.glsl"
#include "local_lighting.glsl"
#include "noise.glsl"
#include "tonemap.glsl"

in vec2 v_uv;

uniform sampler2D u_scene;
uniform sampler2D u_bloom;
uniform sampler2D u_depth;
uniform sampler2D u_rays;
uniform float u_godray_strength;
uniform float u_bloom_intensity;
uniform float u_vignette_strength;
uniform vec2 u_depth_range;
uniform vec2 u_portrait_lens;
uniform vec2 u_inverse_resolution;
uniform float u_ground_ao_radius;
uniform float u_ground_ao_strength;
uniform mat4 u_inverse_view_proj;
uniform mat4 u_view_proj;
uniform vec3 u_camera_position;
uniform vec2 u_fog_range;
uniform float u_time;
uniform int u_mist_count;
uniform vec4 u_mist_seg[24];
uniform vec4 u_mist_info[24];
uniform float u_mist_ceiling[24];
uniform vec4 u_ground_fog;

out vec4 frag_color;

const float k_vignette_inner = 0.55;
const float k_vignette_outer = 1.35;
const vec3 k_vignette_tint = vec3(0.97, 0.97, 0.98);
const float k_night_exposure_lift = 1.55;
const float k_night_bloom_boost = 2.4;
const float k_dusk_exposure_lift = 1.45;
const int k_ao_tap_count = 8;
const int k_ao_ring_count = 3;
const float k_ao_ring_spread[3] = float[3](0.09, 0.26, 0.61);
const float k_ao_ring_weight[3] = float[3](1.0, 0.78, 0.52);
const vec3 k_ao_tint = vec3(0.36, 0.40, 0.47);

const float k_fog_horizon_weight = 0.46;
const float k_fog_horizon_gain = 0.48;
const float k_fog_desaturation = 0.16;
const float k_fog_inscatter_power = 5.0;
const float k_fog_inscatter_gain = 0.42;
const vec3 k_fog_haze_tone = vec3(0.86, 0.84, 0.82);

const float k_ground_fog_gain = 0.05;
const float k_ground_fog_night_gain = 0.16;
const float k_ground_fog_dawn_gain = 0.22;
const float k_ground_fog_weather_gain = 0.12;
const float k_ground_fog_max_opacity = 0.14;
const float k_ground_fog_distance_reach = 34.0;
const vec3 k_ground_fog_lift = vec3(1.02, 1.03, 1.04);
const float k_mist_water_ceiling = 1.7;
const float k_mist_miasma_ceiling = 2.8;
const float k_mist_miasma_gain = 0.72;
const float k_mist_miasma_core = 0.70;
const float k_mist_bank_reach = 3.6;
const float k_mist_bank_ragged = 3.2;
// A miasma bank thins out over a share of its own radius, not a fixed few
// metres: a sixteen-metre cloud that stopped within 3.6 m read as a white disc
// with a hard rim on open grass. Its edge also frays further than a river's.
const float k_mist_miasma_feather = 0.55;
const float k_mist_miasma_ragged = 2.2;
const float k_mist_view_reach = 9.0;
const vec3 k_mist_water_lift = vec3(1.02, 1.04, 1.06);
const float k_mist_water_clear_day = 0.12;
const float k_mist_water_night = 0.65;
const float k_mist_water_low_sun = 1.00;
const float k_mist_water_weather = 1.00;
const float k_mist_water_wetness = 0.70;
const vec3 k_mist_miasma_tint = vec3(0.92, 1.03, 1.02);
const vec3 k_mist_miasma_floor = vec3(0.008, 0.014, 0.014);

const vec2 k_ao_taps[8] = vec2[8](vec2(1.0, 0.0),
                                  vec2(0.7071, 0.7071),
                                  vec2(0.0, 1.0),
                                  vec2(-0.7071, 0.7071),
                                  vec2(-1.0, 0.0),
                                  vec2(-0.7071, -0.7071),
                                  vec2(0.0, -1.0),
                                  vec2(0.7071, -0.7071));

float linear_depth(vec2 uv) {
  float raw = texture(u_depth, uv).r;
  float near_plane = u_depth_range.x;
  float far_plane = u_depth_range.y;
  float ndc = raw * 2.0 - 1.0;
  return (2.0 * near_plane * far_plane) /
         (far_plane + near_plane - ndc * (far_plane - near_plane));
}

vec3 world_position(vec2 uv) {
  float raw = texture(u_depth, uv).r;
  vec4 ndc = vec4(uv * 2.0 - 1.0, raw * 2.0 - 1.0, 1.0);
  vec4 world = u_inverse_view_proj * ndc;
  return world.xyz / world.w;
}

float grounding_occlusion(vec3 world, float center_depth) {
#if !SOI_SURFACE_DETAIL
  return 0.0;
#else
  // Work in the receiving surface's hemisphere. A sloping floor should
  // stay bright, while a shoe or a wall meeting the floor darkens it.
  vec3 dx = dFdx(world);
  vec3 dy = dFdy(world);
  if (u_ground_ao_strength <= 0.0 || center_depth >= u_depth_range.y * 0.999) {
    return 0.0;
  }
  float pixel_size = max(0.0001,
                         center_depth * 2.0 * u_inverse_resolution.y *
                             length(u_inverse_view_proj[1].xyz));
  float radius = max(0.001, u_ground_ao_radius);
  float projected = radius / pixel_size;
  // Avoid using derivatives across silhouettes as surface normals.
  float span = max(length(dx), length(dy)) / pixel_size;
  float reliable =
      (1.0 - smoothstep(5.0, 12.0, span)) * smoothstep(1.0, 4.0, projected);
  if (reliable <= 0.0) {
    return 0.0;
  }
  vec3 n = cross(dx, dy);
  n *= inversesqrt(max(dot(n, n), 1e-18));
  float occlusion = 0.0;
  float weight_total = 0.0;
  for (int ring = 0; ring < k_ao_ring_count; ++ring) {
    float spread = max(1.5, min(52.0, projected) * k_ao_ring_spread[ring]);
    float weight = k_ao_ring_weight[ring];
    for (int tap = 0; tap < k_ao_tap_count; ++tap) {
      vec2 offset = k_ao_taps[tap] * u_inverse_resolution * spread;
      vec3 delta = world_position(v_uv + offset) - world;
      float reach = max(length(delta), 0.0001);
      float horizon = max(0.0, dot(delta, n) / reach - 0.08);
      float falloff = 1.0 - smoothstep(radius * 0.20, radius * 1.24, reach);
      occlusion += horizon * weight * falloff;
    }
    weight_total += weight * float(k_ao_tap_count);
  }
  return reliable * occlusion / weight_total;
#endif
}

float scene_fog_amount(vec3 world) {
  vec3 to_camera = u_camera_position - world;
  float view_distance = max(length(to_camera), 1e-4);
  float horizon = smoothstep(0.20, 0.88, 1.0 - abs(to_camera.y) / view_distance);
  return atmospheric_fog_amount(view_distance,
                                u_fog_range.x,
                                u_fog_range.y,
                                k_fog_horizon_weight,
                                k_fog_horizon_gain * horizon);
}

vec3 fog_color_toward(vec3 world) {
  vec3 view_dir = normalize(world - u_camera_position);
  float toward_sun = clamp(dot(view_dir, environment_primary_direction()), 0.0, 1.0);
  float low_sun = 1.0 - smoothstep(0.10, 0.60, environment_primary_direction().y);
  float inscatter = pow(toward_sun, k_fog_inscatter_power) * k_fog_inscatter_gain *
                    (0.35 + 0.65 * low_sun);
  vec3 sun = environment_primary_color() * environment_primary_intensity();
  vec3 haze = environment_horizon_haze() * k_fog_haze_tone;
  return haze + sun * inscatter;
}

const float k_aerial_clear_distance = 130.0;
const float k_aerial_reach = 560.0;
const float k_aerial_onset = 1.7;
const float k_aerial_scale_height = 55.0;
const float k_aerial_max = 0.93;
const float k_aerial_horizon_match = 1.22;
const float k_aerial_desaturation = 0.32;
const float k_aerial_night_share = 0.45;
const float k_aerial_haze_neutral = 0.50;
const vec3 k_aerial_haze_warmth = vec3(1.05, 1.02, 0.95);
const float k_aerial_haze_gain = 1.12;

float aerial_haze_amount(vec3 world) {
  vec3 ray = world - u_camera_position;
  float view_distance = length(ray);
  float through = max(view_distance - k_aerial_clear_distance, 0.0);
  if (through <= 0.0) {
    return 0.0;
  }
  float low = max(min(world.y, u_camera_position.y), 0.0) / k_aerial_scale_height;
  float span = abs(ray.y) / k_aerial_scale_height;
  float density = exp(-low) * ((span > 1e-3) ? (1.0 - exp(-span)) / span : 1.0);
  float weather = 1.0 + clamp(environment_fog_density() * 20.0, 0.0, 0.4);

  float amount =
      1.0 - exp(-pow(through * density * weather / k_aerial_reach, k_aerial_onset));
  amount *= mix(1.0, k_aerial_night_share, environment_night_amount());
  return min(amount, k_aerial_max);
}

vec3 aerial_haze_color(vec3 world, float amount) {
  vec3 haze = fog_color_toward(world) / k_fog_haze_tone;
  float luma = dot(haze, vec3(0.2126, 0.7152, 0.0722));
  vec3 veil = mix(haze, vec3(luma), k_aerial_haze_neutral) * k_aerial_haze_warmth *
              k_aerial_haze_gain;
  vec3 horizon = environment_horizon_haze() * k_aerial_horizon_match;
  float far = smoothstep(0.45, 1.0, amount / k_aerial_max);
  return mix(veil, horizon, far) * environment_exposure();
}

float valley_fog(vec3 world) {
  float strength = u_ground_fog.z;
  if (strength <= 0.0) {
    return 0.0;
  }
  float floor_y = u_ground_fog.x;
  float ceiling_y = max(u_ground_fog.y, floor_y + 0.05);
  float low = 1.0 - smoothstep(floor_y, ceiling_y, world.y);
  low *= low;
  float drift =
      soi_value_noise_e2c097(world.xz * 0.045 + vec2(u_time * 0.030, -u_time * 0.018));
  float swirl =
      soi_value_noise_e2c097(world.xz * 0.14 - vec2(u_time * 0.012, u_time * 0.021));
  float patch = smoothstep(0.34, 0.80, 0.60 * drift + 0.40 * swirl);
  float breakup = 0.06 + 0.94 * patch * patch;
  float view_distance = length(u_camera_position - world);
  float thickness = 1.0 - exp(-view_distance / k_ground_fog_distance_reach);
  float night = environment_night_amount();
  float dawn = environment_low_sun_amount();
  float weather = clamp(environment_fog_density() * 40.0, 0.0, 1.0);
  float time_gain = k_ground_fog_gain + night * k_ground_fog_night_gain +
                    dawn * k_ground_fog_dawn_gain + weather * k_ground_fog_weather_gain;
  return clamp(strength * low * breakup * (0.25 + 0.75 * thickness) * time_gain,
               0.0,
               k_ground_fog_max_opacity);
}

float water_mist_condition() {
  float night = environment_night_amount() * k_mist_water_night;
  float low_sun = environment_low_sun_amount() * k_mist_water_low_sun;
  float weather =
      smoothstep(0.005, 0.024, environment_fog_density()) * k_mist_water_weather;
  float wet = environment_wetness() * k_mist_water_wetness;
  float condition = clamp(max(max(night, low_sun), max(weather, wet)), 0.0, 1.0);
  return mix(k_mist_water_clear_day, 1.0, condition);
}

vec2 ground_mist(vec3 world) {
  if (u_mist_count == 0) {
    return vec2(0.0);
  }
  float drift =
      soi_value_noise_e2c097(world.xz * 0.09 + vec2(u_time * 0.045, -u_time * 0.028));
  float swirl =
      soi_value_noise_e2c097(world.xz * 0.23 - vec2(u_time * 0.020, u_time * 0.034));

  float water = 0.0;
  float miasma = 0.0;
  for (int i = 0; i < u_mist_count; ++i) {
    vec2 a = u_mist_seg[i].xy;
    vec2 b = u_mist_seg[i].zw;
    vec2 pa = world.xz - a;
    vec2 ba = b - a;
    float t = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-4), 0.0, 1.0);
    float edge = length(pa - ba * t) - u_mist_info[i].x;
    bool is_miasma = u_mist_info[i].z > 0.5;
    float outer_reach =
        is_miasma ? max(k_mist_bank_reach, k_mist_miasma_feather * u_mist_info[i].x)
                  : k_mist_bank_reach;
    float ragged = is_miasma ? k_mist_miasma_ragged * outer_reach : k_mist_bank_ragged;
    float ragged_edge = edge + (drift - 0.5) * ragged;

    float inner_reach = is_miasma ? -k_mist_miasma_core * u_mist_info[i].x : 0.0;
    float lateral = 1.0 - smoothstep(inner_reach, outer_reach, ragged_edge);
    lateral *= lateral;
    float ceiling = u_mist_ceiling[i] > 0.0
                        ? u_mist_ceiling[i]
                        : (is_miasma ? k_mist_miasma_ceiling : k_mist_water_ceiling);
    float rise = world.y - u_mist_info[i].w;
    float vertical = 1.0 - smoothstep(0.15 * ceiling, ceiling, rise);
    float amount = u_mist_info[i].y * lateral * vertical;
    if (is_miasma) {
      float head_room = 1.0 - smoothstep(0.08 * ceiling, 0.55 * ceiling, rise);
      amount *= k_mist_miasma_gain * mix(0.55, 1.0, head_room);
      miasma = max(miasma, amount);
    } else {
      water = max(water, amount);
    }
  }
  float patch = smoothstep(0.30, 0.72, 0.62 * drift + 0.38 * swirl);
  float view_distance = length(u_camera_position - world);
  float depth_through = 1.0 - exp(-view_distance / k_mist_view_reach);
  float water_patch = smoothstep(0.40, 0.80, 0.62 * drift + 0.38 * swirl);
  float water_breakup = 0.05 + 0.95 * water_patch;
  float miasma_breakup = 0.25 + 0.75 * patch;
  return clamp(
      vec2(water * water_breakup * water_mist_condition(), miasma * miasma_breakup) *
          depth_through,
      0.0,
      1.0);
}

// Gloom: beyond the reach of every lantern and fire the world falls to a cold
// silhouette. Flames and magic keep their own brightness.
const float k_gloom_floor = 0.16;
const vec3 k_gloom_tint = vec3(0.62, 0.80, 1.10);
const float k_gloom_sky = 0.42;
const float k_gloom_reach = 1.15;
// Against so much dark, several fire bowls on one wall burn out to white.
const float k_gloom_shoulder = 0.34;
const float k_gloom_rolloff = 1.6;

float lantern_light(vec3 world) {
  float lit = 0.0;
  int count = clamp(int(u_local_light_meta.x + 0.5), 0, SOI_MAX_LOCAL_LIGHTS);
  float ragged =
      (soi_value_noise_e2c097(world.xz * 0.35 + vec2(u_time * 0.05)) - 0.5) * 1.6;
  for (int i = 0; i < count; ++i) {
    float reach = u_local_position_radius[i].w * k_gloom_reach;
    float away = length(u_local_position_radius[i].xz - world.xz) + ragged;
    float strength = clamp(u_local_color_intensity[i].w * 1.35, 0.0, 1.0);
    float pool = (1.0 - smoothstep(reach * 0.30, reach, away)) * strength;
    lit = 1.0 - (1.0 - lit) * (1.0 - pool);
  }
  return lit;
}

vec3 apply_gloom(vec3 color, vec3 world, bool has_geometry) {
  float gloom = environment_gloom();
  if (gloom <= 0.0) {
    return color;
  }
  if (!has_geometry) {
    return color * mix(1.0, k_gloom_sky, gloom);
  }
  float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
  float over = max(luma - k_gloom_shoulder, 0.0);
  color /= 1.0 + over * k_gloom_rolloff * gloom;
  float lit = max(lantern_light(world), smoothstep(0.42, 0.95, luma));
  float dark = (1.0 - lit) * gloom;
  vec3 drowned =
      vec3(luma) * k_gloom_tint * k_gloom_floor + color * k_gloom_floor * 0.55;
  return mix(color, drowned, dark);
}

float night_amount() {
  return environment_night_amount();
}

float dusk_amount() {
  vec3 primary = environment_primary_color();
  float warm = smoothstep(0.15, 0.55, primary.r - primary.b);
  float low_sun = 1.0 - smoothstep(0.12, 0.55, environment_primary_direction().y);
  return clamp(warm * low_sun, 0.0, 1.0);
}

// A fixed sub-code-value dither breaks up bands in the sky and shadows.
// Changing it with the clock made even a paused scene crawl.
vec3 display_dither(vec3 color) {
  float threshold =
      fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
  return color + (threshold - 0.5) / 255.0;
}

const int k_far_blur_taps = 8;
const float k_far_blur_radius = 2.6;
const float k_far_blur_start = 0.35;
const vec2 k_far_blur_offsets[8] = vec2[8](vec2(1.0, 0.0),
                                           vec2(0.7071, 0.7071),
                                           vec2(0.0, 1.0),
                                           vec2(-0.7071, 0.7071),
                                           vec2(-1.0, 0.0),
                                           vec2(-0.7071, -0.7071),
                                           vec2(0.0, -1.0),
                                           vec2(0.7071, -0.7071));

vec3 finite_or_black(vec3 c) {
  return (any(isnan(c)) || any(isinf(c))) ? vec3(0.0) : c;
}

// Only a close perspective camera with a narrow field of view opens this
// aperture. Keep the subject and everything in front of it sharp, so moving
// hands and weapons never blur across a face. Reject taps on the near side
// of the focus plane to stop dark silhouettes bleeding onto the background.
vec3 portrait_background(vec3 centre, float depth) {
#if SOI_QUALITY_TIER >= SOI_TIER_HIGH
  float aperture = u_portrait_lens.y;
  if (aperture <= 0.0) {
    return centre;
  }
  float sharp_end = 1.16 * u_portrait_lens.x + 0.12;
  float defocus = max(0.0, 1.0 - sharp_end / max(depth, 0.001));
  float radius = min(16.0, 0.013 * defocus * aperture / u_inverse_resolution.y);
  if (radius < 0.5) {
    return centre;
  }
#if SOI_QUALITY_TIER >= SOI_TIER_ULTRA
  const int samples = 28;
#else
  const int samples = 16;
#endif
  float angle =
      6.2831853 *
      fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
  vec2 step_dir = vec2(cos(angle), sin(angle));
  const mat2 rotation = mat2(-0.73737, 0.67549, -0.67549, -0.73737);
  // A fixed pattern in screen space makes a stationary shot deterministic.
  vec3 total = centre;
  float weights = 1.0;
  for (int i = 0; i < samples; ++i) {
    float r = radius * sqrt((float(i) + 0.35) / float(samples));
    vec2 sample_uv = clamp(v_uv + u_inverse_resolution * step_dir * r, 0.0, 1.0);
    step_dir = rotation * step_dir;
    float z = linear_depth(sample_uv);
    float weight = smoothstep(sharp_end, sharp_end * 1.19, z);
    vec3 surface = finite_or_black(textureLod(u_scene, sample_uv, 0.0).rgb);
    weight *= 1.0 + min(0.65, 0.28 * max(surface.r, max(surface.g, surface.b)));
    total += weight * surface;
    weights += weight;
  }
  return mix(centre, total / weights, smoothstep(0.5, 1.8, radius));
#else
  return centre;
#endif
}

vec3 far_softened_scene(float fog) {
  vec3 center = finite_or_black(texture(u_scene, v_uv).rgb);
#if !SOI_SURFACE_DETAIL
  return center;
#else
  float amount = smoothstep(k_far_blur_start, 1.0, fog);
  if (amount <= 0.0) {
    return center;
  }
  vec3 sum = center;
  float radius = k_far_blur_radius * amount;
  for (int i = 0; i < k_far_blur_taps; ++i) {
    sum += finite_or_black(
        texture(u_scene, v_uv + k_far_blur_offsets[i] * u_inverse_resolution * radius)
            .rgb);
  }
  return mix(center, sum / float(k_far_blur_taps + 1), amount);
#endif
}

// Low sun lights the dust that hangs in streets and over fields. It lies close
// to the ground, so a camera looking down through it sees little and a camera
// looking along a street toward the sun sees the far end dissolve in gold.
const float k_sun_haze_reach = 240.0;
const float k_sun_haze_scale_height = 16.0;
const float k_sun_haze_max = 0.30;
const float k_sun_haze_back_share = 0.07;
const float k_sun_haze_gain = 0.40;
const vec3 k_sun_haze_tone = vec3(1.00, 0.93, 0.80);

float sun_haze_amount(vec3 world) {
  float low_sun = environment_low_sun_amount();
  if (low_sun <= 0.0) {
    return 0.0;
  }
  vec3 ray = world - u_camera_position;
  float view_distance = max(length(ray), 1e-4);
  float low = max(min(world.y, u_camera_position.y), 0.0) / k_sun_haze_scale_height;
  float span = abs(ray.y) / k_sun_haze_scale_height;
  float density = exp(-low) * ((span > 1e-3) ? (1.0 - exp(-span)) / span : 1.0);
  float toward_sun = clamp(
      dot(ray / view_distance, environment_primary_direction()) * 0.5 + 0.5, 0.0, 1.0);
  float phase = mix(k_sun_haze_back_share, 1.0, toward_sun * toward_sun * toward_sun);
  float amount = 1.0 - exp(-view_distance * density / k_sun_haze_reach);
  return min(amount * phase * low_sun, k_sun_haze_max);
}

vec3 sun_haze_color() {
  vec3 sun = environment_primary_color() * min(environment_primary_intensity(), 0.85);
  return mix(environment_horizon_haze(), sun * k_sun_haze_tone, 0.72) *
         (k_sun_haze_gain * environment_exposure());
}

#if SOI_QUALITY_TIER >= SOI_TIER_ULTRA
#define SOI_MIRROR_STEPS 40
#elif SOI_QUALITY_TIER >= SOI_TIER_HIGH
#define SOI_MIRROR_STEPS 22
#else
#define SOI_MIRROR_STEPS 0
#endif

const float k_mirror_reach_min = 14.0;
const float k_mirror_reach_max = 260.0;
const float k_mirror_ripple = 0.085;
const float k_mirror_base = 0.10;
const float k_mirror_fresnel_gain = 1.15;
const float k_mirror_max = 0.80;
const vec3 k_mirror_tint = vec3(0.80, 0.88, 0.90);

// Water marked by the water pass mirrors what stands over it: hulls, quays,
// walls. The ray is marched against the depth buffer, so only what is on
// screen can be mirrored; the water's own sky reflection covers the rest.
vec4 water_mirror(vec3 world, float mark) {
#if SOI_MIRROR_STEPS == 0
  return vec4(0.0);
#else
  vec3 to_water = world - u_camera_position;
  float view_distance = max(length(to_water), 1e-4);
  vec3 view_dir = to_water / view_distance;

  vec2 point = world.xz;
  vec2 ripple =
      vec2(soi_value_noise_e2c097(point * 0.85 + vec2(u_time * 0.31, 3.0)),
           soi_value_noise_e2c097(point * 0.85 + vec2(41.0, -u_time * 0.27))) -
      0.5;
  ripple +=
      0.45 * (vec2(soi_value_noise_e2c097(point * 2.9 - vec2(u_time * 0.52, 0.0)),
                   soi_value_noise_e2c097(point * 2.9 + vec2(9.0, u_time * 0.44))) -
              0.5);
  float calm_with_distance = 1.0 / (1.0 + view_distance * 0.012);
  vec3 normal = normalize(vec3(ripple.x * k_mirror_ripple * calm_with_distance,
                               1.0,
                               ripple.y * k_mirror_ripple * calm_with_distance));
  vec3 mirrored = reflect(view_dir, normal);
  mirrored.y = max(mirrored.y, 0.015);
  mirrored = normalize(mirrored);

  float facing = clamp(dot(-view_dir, normal), 0.0, 1.0);
  float fresnel = pow(1.0 - facing, 5.0);
  float strength =
      min(k_mirror_base + fresnel * k_mirror_fresnel_gain, k_mirror_max) * mark;

  float reach = clamp(view_distance * 1.6, k_mirror_reach_min, k_mirror_reach_max);
  // Interleaved gradient noise: neighbouring pixels start at evenly spread
  // offsets, so a missed step shows as fine grain and not as speckle.
  float jitter =
      fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
  float previous = 0.0;
  for (int step_index = 0; step_index < SOI_MIRROR_STEPS; ++step_index) {
    float fraction = (float(step_index) + jitter) / float(SOI_MIRROR_STEPS);
    float travelled = reach * fraction * fraction;
    vec4 clip = u_view_proj * vec4(world + mirrored * travelled, 1.0);
    if (clip.w <= 0.0) {
      break;
    }
    vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
      break;
    }
    float behind = clip.w - linear_depth(uv);
    float thickness = max((travelled - previous) * 1.6, 1.2);
    if (behind > 0.02 && behind < thickness) {
      float near = previous;
      float far = travelled;
      for (int refine = 0; refine < 4; ++refine) {
        float middle = 0.5 * (near + far);
        vec4 probe = u_view_proj * vec4(world + mirrored * middle, 1.0);
        vec2 probe_uv = probe.xy / probe.w * 0.5 + 0.5;
        if (probe.w - linear_depth(probe_uv) > 0.0) {
          far = middle;
        } else {
          near = middle;
        }
      }
      vec4 hit = u_view_proj * vec4(world + mirrored * far, 1.0);
      vec2 hit_uv = clamp(hit.xy / hit.w * 0.5 + 0.5, vec2(0.0), vec2(1.0));
      vec4 seen = texture(u_scene, hit_uv);
      if (seen.a > 1.05) {
        return vec4(0.0);
      }
      vec2 border = min(hit_uv, 1.0 - hit_uv);
      float inside = smoothstep(0.0, 0.06, min(border.x, border.y));
      float nearness = 1.0 - smoothstep(0.75, 1.0, far / reach);
      return vec4(finite_or_black(seen.rgb) * k_mirror_tint,
                  strength * inside * nearness);
    }
    previous = travelled;
  }
  return vec4(0.0);
#endif
}

void main() {
  float center_depth = linear_depth(v_uv);
  bool has_geometry = center_depth < u_depth_range.y * 0.999;
  vec3 world = has_geometry ? world_position(v_uv) : vec3(0.0);
  float ao = grounding_occlusion(world, center_depth);
  float fog = has_geometry ? scene_fog_amount(world) : 0.0;
  vec3 scene = portrait_background(far_softened_scene(fog), center_depth);
  vec3 combined = scene;
  float water_mark = clamp(texture(u_scene, v_uv).a - 1.0, 0.0, 1.0);
  if (has_geometry && water_mark > 0.0) {
    vec4 mirror = water_mirror(world, water_mark);
    combined = mix(combined, mirror.rgb, mirror.a);
  }
  if (u_bloom_intensity > 0.0) {
    combined += finite_or_black(texture(u_bloom, v_uv).rgb) * u_bloom_intensity *
                mix(1.0, k_night_bloom_boost, environment_darkness_amount());
  }
  if (u_godray_strength > 0.0) {
    float rays = texture(u_rays, v_uv).r;
    rays = (isnan(rays) || isinf(rays)) ? 0.0 : rays;
    // Keep beams over distant silhouettes, without bleaching nearby walls
    // and faces or adding a second halo over an unobstructed sky.
    float air = has_geometry ? smoothstep(0.0, 18.0, center_depth) : 0.38;
    combined += environment_primary_color() * environment_primary_intensity() *
                (rays * u_godray_strength * air);
  }

  float occlusion = clamp(ao * u_ground_ao_strength, 0.0, 1.0);
  combined = mix(combined, combined * k_ao_tint, occlusion);

  if (has_geometry) {
    vec2 mist = ground_mist(world);
    float valley = valley_fog(world);
    combined = mix(combined, fog_color_toward(world) * k_ground_fog_lift, valley);
    combined = mix(combined, environment_fog_color() * k_mist_water_lift, mist.x);
    combined = mix(combined,
                   environment_fog_color() * k_mist_miasma_tint + k_mist_miasma_floor,
                   mist.y);

    float aerial = aerial_haze_amount(world);
    float aerial_luma = dot(combined, vec3(0.2126, 0.7152, 0.0722));
    combined = mix(combined, vec3(aerial_luma), aerial * k_aerial_desaturation);
    combined = mix(combined, aerial_haze_color(world, aerial), aerial);
    combined = mix(combined, sun_haze_color(), sun_haze_amount(world));

    float haze_luma = dot(combined, vec3(0.2126, 0.7152, 0.0722));
    combined = mix(combined, vec3(haze_luma), fog * k_fog_desaturation);
    vec3 fog_tone = mix(fog_color_toward(world),
                        environment_horizon_haze() * k_aerial_horizon_match *
                            environment_exposure(),
                        smoothstep(0.55, 0.94, fog));
    combined = mix(combined, fog_tone, fog);
  }

  combined = apply_gloom(combined, world, has_geometry);

  float night = night_amount();
  float dusk = dusk_amount();
  combined *=
      mix(1.0, k_night_exposure_lift, night) * mix(1.0, k_dusk_exposure_lift, dusk);
  // Warm sunlight over blue ambient light can leave purple shadows.
  // Temper just that overlap in the lower midtones. Keep emissive colours
  // and the team colours in direct sun untouched.
  if (has_geometry) {
    float value = dot(combined, k_soi_grade_luma);
    float shade = 1.0 - smoothstep(0.08, 0.42, value);
    float violet = max(min(combined.r, combined.b) - combined.g, 0.0);
    combined.g += violet * (0.65 * shade * dusk);
    combined = mix(combined, vec3(value), 0.12 * night * shade);
  }
  vec3 graded = soi_finalize(combined);
  graded = soi_time_of_day_grade(graded, night, dusk);
  graded = soi_display_encode(graded);
  graded = soi_daylight_finish(graded, environment_clear_daylight());

  vec2 centered = v_uv * 2.0 - 1.0;
  float falloff = smoothstep(k_vignette_inner, k_vignette_outer, length(centered));
  float vignette = 1.0 - falloff * u_vignette_strength;
  graded = mix(graded * k_vignette_tint, graded, vignette);
  graded *= vignette;
#if SOI_SURFACE_DETAIL
  graded = display_dither(graded);
#endif

  frag_color = vec4(clamp(graded, 0.0, 1.0), 1.0);
}
