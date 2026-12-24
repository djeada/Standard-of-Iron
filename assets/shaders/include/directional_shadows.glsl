#include "environment_lighting.glsl"
const int SOI_MAX_SHADOW_CASCADES = 4;

layout(std140) uniform DirectionalShadows {
  mat4 u_shadow_light_vp[SOI_MAX_SHADOW_CASCADES];
  vec4 u_shadow_split_distances;
  vec4 u_shadow_params;
  vec4 u_shadow_camera_position;
  vec4 u_shadow_bias;
  vec4 u_shadow_cascade_texel_world;
  vec4 u_shadow_cascade_depth_span;
};

uniform sampler2DArrayShadow u_directional_shadow_map;
uniform sampler2DArrayShadow u_directional_shadow_map_far;

uniform sampler2DArray u_directional_shadow_depth;

vec3 environment_primary_direction();
vec3 environment_shadow_tint();
float environment_shadow_strength();
float environment_shadow_softness();

const float k_shadow_penumbra_clear_m = 0.045;
const float k_shadow_penumbra_overcast_m = 0.34;
const float k_shadow_min_spread_texels = 0.55;
const float k_shadow_max_spread_texels = 3.0;
const float k_shadow_far_fade_start = 0.82;

#if SOI_QUALITY_TIER >= SOI_TIER_HIGH
#define SOI_SHADOW_PCF_RADIUS 2
#else
#define SOI_SHADOW_PCF_RADIUS 1
#endif
#if SOI_QUALITY_TIER >= SOI_TIER_ULTRA
#define SOI_SHADOW_PCSS 1
#else
#define SOI_SHADOW_PCSS 0
#endif
const float k_shadow_pcss_light_size_m = 0.55;
const float k_shadow_pcss_search_m = 1.6;
const float k_shadow_pcss_max_spread_texels = 9.0;
const float k_shadow_probe_all_lit = 8.999;

#if SOI_SHADOW_PCSS

float shadow_blocker_depth(vec3 projected, int cascade, float search_texels) {
  vec2 step_uv = vec2(search_texels * 0.5 * u_shadow_params.z);
  float blocker_sum = 0.0;
  float blocker_count = 0.0;
  for (int y = -2; y <= 2; ++y) {
    for (int x = -2; x <= 2; ++x) {
      vec2 uv = projected.xy + vec2(x, y) * step_uv;
      float depth = texture(u_directional_shadow_depth, vec3(uv, float(cascade))).r;
      if (depth < projected.z) {
        blocker_sum += depth;
        blocker_count += 1.0;
      }
    }
  }
  return blocker_count > 0.0 ? blocker_sum / blocker_count : -1.0;
}

float shadow_footprint_probe(vec3 projected,
                             float layer,
                             float compare_depth,
                             float spread_uv) {
  float lit = 0.0;
  for (int y = -1; y <= 1; ++y) {
    for (int x = -1; x <= 1; ++x) {
      lit += texture(u_directional_shadow_map,
                     vec4(projected.xy + vec2(x, y) * spread_uv, layer, compare_depth));
    }
  }
  return lit;
}
#endif

float shadow_light_at(vec2 uv, float layer, float compare_depth, bool in_far_atlas) {
  vec4 lookup = vec4(uv, layer, compare_depth);
  return in_far_atlas ? texture(u_directional_shadow_map_far, lookup)
                      : texture(u_directional_shadow_map, lookup);
}

// Looks for the edge of a shadow around a point: 0 is all dark, 1 is all lit, and only
// in between is there an edge to soften. No two lookups share a row, a column or a
// diagonal, so that not even the shadow of a spear slips through.
#define SOI_SCOUT(x, y) shadow_light_at(uv + vec2(x, y) * reach, layer, depth, wide)
float scout_shadow_near(vec2 uv, float layer, float depth, float reach, bool wide) {
  return 0.25 * (SOI_SCOUT(-1.0, -0.3333) + SOI_SCOUT(-0.3333, 1.0) +
                 SOI_SCOUT(0.3333, -1.0) + SOI_SCOUT(1.0, 0.3333));
}

float scout_shadow_wide(vec2 uv, float layer, float depth, float reach, bool wide) {
  return 0.125 * (SOI_SCOUT(-1.0, 0.1429) + SOI_SCOUT(-0.7143, 0.7143) +
                  SOI_SCOUT(-0.4286, -1.0) + SOI_SCOUT(-0.1429, -0.4286) +
                  SOI_SCOUT(0.1429, 1.0) + SOI_SCOUT(0.4286, 0.4286) +
                  SOI_SCOUT(0.7143, -0.1429) + SOI_SCOUT(1.0, -0.7143));
}
#undef SOI_SCOUT

// `per_corner`: the result is spread over whole triangles, which hides how coarse a
// few lookups are.
float sample_shadow_cascade(vec3 world_position,
                            vec3 normal,
                            int cascade,
                            bool per_corner) {
  vec3 n = normalize(normal);
  vec3 l = environment_primary_direction();
  float ndl = clamp(dot(n, l), 0.0, 1.0);
  float slope = sqrt(max(1.0 - ndl * ndl, 0.0));

  float texel_world = max(u_shadow_cascade_texel_world[cascade], 1e-5);
  float depth_span = max(u_shadow_cascade_depth_span[cascade], 1e-3);

  vec3 offset_position = world_position + n * (texel_world * u_shadow_bias.y * slope);

  vec4 light_clip = u_shadow_light_vp[cascade] * vec4(offset_position, 1.0);
  vec3 projected = light_clip.xyz / max(light_clip.w, 0.00001);
  projected = projected * 0.5 + 0.5;
  if (projected.z <= 0.0 || projected.z >= 1.0 ||
      any(lessThan(projected.xy, vec2(0.0))) ||
      any(greaterThan(projected.xy, vec2(1.0)))) {
    return 0.0;
  }

  int near_cascade_count = int(u_shadow_camera_position.w + 0.5);
  bool in_far_atlas = cascade >= near_cascade_count;
  float layer = float(in_far_atlas ? cascade - near_cascade_count : cascade);
  float texel_uv = in_far_atlas ? u_shadow_bias.w : u_shadow_params.z;

  float bias_world = u_shadow_bias.x + texel_world * 0.5 * slope;
  float compare_depth = projected.z - bias_world / depth_span;

  float penumbra_world = mix(k_shadow_penumbra_clear_m,
                             k_shadow_penumbra_overcast_m,
                             environment_shadow_softness());
  float spread = clamp(penumbra_world / texel_world,
                       k_shadow_min_spread_texels,
                       k_shadow_max_spread_texels);

#if SOI_SHADOW_PCSS
  float light =
      in_far_atlas
          ? scout_shadow_near(
                projected.xy, layer, compare_depth, spread * texel_uv, in_far_atlas)
          : scout_shadow_wide(projected.xy,
                              layer,
                              compare_depth,
                              k_shadow_pcss_max_spread_texels * texel_uv,
                              in_far_atlas);
#else
  float light = scout_shadow_near(
      projected.xy, layer, compare_depth, spread * texel_uv, in_far_atlas);
#endif
  if (per_corner || light < 0.001 || light > 0.999) {
    return 1.0 - light;
  }

#if SOI_SHADOW_PCSS

  if (!in_far_atlas) {
    float search_texels = clamp(k_shadow_pcss_search_m / texel_world, 2.0, 24.0);
    float blocker = shadow_blocker_depth(projected, cascade, search_texels);
    if (blocker < 0.0) {

      float lit =
          shadow_footprint_probe(projected, layer, compare_depth, spread * texel_uv);
      if (lit >= k_shadow_probe_all_lit) {
        return 0.0;
      }
#if SOI_SHADOW_PCF_RADIUS == 2
      // The probe already sampled all nine even/even taps of the 5x5 filter.
      // Keep exactly that footprint, even on a partially covered receiver.
      float half_step = 0.5 * spread * texel_uv;
      for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
          if ((x & 1) != 0 || (y & 1) != 0) {
            vec2 uv = projected.xy + vec2(x, y) * half_step;
            lit += texture(u_directional_shadow_map, vec4(uv, layer, compare_depth));
          }
        }
      }
      return 1.0 - lit / 25.0;
#endif
    } else {
      float gap_world = max(compare_depth - blocker, 0.0) * depth_span;
      float soft_world = gap_world * k_shadow_pcss_light_size_m /
                         max(gap_world + k_shadow_pcss_light_size_m * 0.5, 0.05);
      spread = clamp(max(spread, soft_world / texel_world),
                     k_shadow_min_spread_texels,
                     k_shadow_pcss_max_spread_texels);
    }
  }
#endif

  const int radius = SOI_SHADOW_PCF_RADIUS;
  float step_texels = spread / float(radius);
  vec2 step_uv = vec2(step_texels * texel_uv);

  float lit = 0.0;
  float samples = 0.0;
  for (int y = -radius; y <= radius; ++y) {
    for (int x = -radius; x <= radius; ++x) {
      vec4 lookup = vec4(projected.xy + vec2(x, y) * step_uv, layer, compare_depth);
      lit += in_far_atlas ? texture(u_directional_shadow_map_far, lookup)
                          : texture(u_directional_shadow_map, lookup);
      samples += 1.0;
    }
  }
  return 1.0 - lit / max(samples, 1.0);
}

float directional_shadow_occlusion(vec3 world_position, vec3 normal, bool per_corner) {
#if SOI_QUALITY_TIER <= SOI_TIER_LOW

  return 0.0;
#else
  if (u_shadow_params.x < 0.5) {
    return 0.0;
  }

  float camera_distance = length(world_position - u_shadow_camera_position.xyz);
  int cascade = 0;
  if (camera_distance > u_shadow_split_distances.x)
    cascade = 1;
  if (camera_distance > u_shadow_split_distances.y)
    cascade = 2;
  if (camera_distance > u_shadow_split_distances.z)
    cascade = 3;
  int cascade_count = int(u_shadow_params.y);
  cascade = min(cascade, cascade_count - 1);

  float shadow = sample_shadow_cascade(world_position, normal, cascade, per_corner);
  if (cascade < cascade_count - 1) {
    float split = u_shadow_split_distances[cascade];
    float blend_width = max(split * u_shadow_bias.z, 0.001);
    float blend = smoothstep(split - blend_width, split, camera_distance);
    if (blend > 0.0) {
      float next_shadow =
          sample_shadow_cascade(world_position, normal, cascade + 1, per_corner);
      shadow = mix(shadow, next_shadow, blend);
    }
  }

  float shadow_far = u_shadow_split_distances[cascade_count - 1];
  float far_fade =
      1.0 -
      smoothstep(shadow_far * k_shadow_far_fade_start, shadow_far, camera_distance);
  return shadow * far_fade;
#endif
}

float directional_shadow_occlusion(vec3 world_position, vec3 normal) {
  return directional_shadow_occlusion(world_position, normal, false);
}

float directional_shadow_amount(vec3 world_position, vec3 normal, bool per_corner) {
  float amount = directional_shadow_occlusion(world_position, normal, per_corner) *
                 environment_shadow_strength();
  float cloud = environment_cloud_shadow_amount(world_position);
  amount = 1.0 - (1.0 - clamp(amount, 0.0, 1.0)) * (1.0 - cloud);
  return clamp(amount, 0.0, 1.0);
}

float directional_shadow_amount(vec3 world_position, vec3 normal) {
  return directional_shadow_amount(world_position, normal, false);
}

vec3 apply_directional_shadow(vec3 lit_color, vec3 world_position, vec3 normal) {
  return mix(lit_color,
             lit_color * environment_shadow_tint(),
             directional_shadow_amount(world_position, normal));
}

vec3 apply_directional_shadow(vec3 lit_color,
                              vec3 world_position,
                              vec3 normal,
                              float direct_share) {
  float amount = directional_shadow_occlusion(world_position, normal) *
                 environment_shadow_strength();
  float cloud = environment_cloud_shadow_amount(world_position);
  amount = 1.0 - (1.0 - clamp(amount, 0.0, 1.0)) * (1.0 - cloud);
  amount *= clamp(direct_share, 0.0, 1.0);
  return mix(lit_color, lit_color * environment_shadow_tint(), clamp(amount, 0.0, 1.0));
}
