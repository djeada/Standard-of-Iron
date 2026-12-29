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

// Stagger the taps so a thin upright never crosses a whole column at once.
// Both axes stay within the radius tested by the scouts.
const mat2 k_shadow_grid = mat2(0.75, 0.25, -0.25, 0.75);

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

#if SOI_SHADOW_PCSS
// Filter blocker distances and coverage separately. Interpolating raw depth across
// a silhouette would put the blocker somewhere between the caster and the sky.
vec2 shadow_blockers(vec2 uv, float layer, float compare_depth, float depth_span) {
  vec2 texel = uv / u_shadow_params.z - 0.5;
  vec2 f = fract(texel);
  vec3 at = vec3((floor(texel) + 0.5) * u_shadow_params.z, layer);
  vec4 depths =
      vec4(textureLodOffset(u_directional_shadow_depth, at, 0.0, ivec2(0, 0)).r,
           textureLodOffset(u_directional_shadow_depth, at, 0.0, ivec2(1, 0)).r,
           textureLodOffset(u_directional_shadow_depth, at, 0.0, ivec2(0, 1)).r,
           textureLodOffset(u_directional_shadow_depth, at, 0.0, ivec2(1, 1)).r);
  vec4 gap = (compare_depth - depths) * depth_span;
  vec4 weight =
      vec4(1.0 - f.x, f.x, 1.0 - f.x, f.x) * vec4(1.0 - f.y, 1.0 - f.y, f.y, f.y);
  weight *= smoothstep(0.0, 0.02, gap);
  return vec2(dot(weight, gap), dot(weight, vec4(1.0)));
}
#endif

float shadow_light_at(vec2 uv, float layer, float compare_depth, bool in_far_atlas) {
  vec4 lookup = vec4(uv, layer, compare_depth);
  return in_far_atlas ? texture(u_directional_shadow_map_far, lookup)
                      : texture(u_directional_shadow_map, lookup);
}

// A few staggered samples find edges before paying for the full filter.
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

// How a shadow is looked up. Per corner, the result is spread over whole triangles,
// which hides how coarse a few lookups are. A plain one has an edge of even width, from
// four lookups so close together that no steps show in it.
const int k_shadow_soft = 0;
const int k_shadow_per_corner = 1;
const int k_shadow_plain = 2;
const float k_shadow_plain_spread_texels = 1.1;

float sample_shadow_cascade(vec3 world_position, vec3 normal, int cascade, int lookup) {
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

  if (lookup == k_shadow_plain) {
    return 1.0 - scout_shadow_near(projected.xy,
                                   layer,
                                   compare_depth,
                                   k_shadow_plain_spread_texels * texel_uv,
                                   in_far_atlas);
  }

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
  if (lookup == k_shadow_per_corner) {
    return 1.0 - light;
  }

  // A thin caster can fall between the outer probes. Reuse this central
  // sample in the final filter, since the width does not move it.
  float center = shadow_light_at(projected.xy, layer, compare_depth, in_far_atlas);
  float estimate = mix(light, center, 0.2);
  float edge = min(estimate, 1.0 - estimate);
  if (edge <= 0.001) {
    return 1.0 - estimate;
  }

#if SOI_SHADOW_PCSS
  if (!in_far_atlas) {
    float search_texels = clamp(
        k_shadow_pcss_search_m / texel_world, 2.0, k_shadow_pcss_max_spread_texels);
    mat2 probe_step = k_shadow_grid * (search_texels * texel_uv);
    vec2 blocker = vec2(0.0);
    for (int y = -1; y <= 1; ++y) {
      for (int x = -1; x <= 1; ++x) {
        vec2 uv = projected.xy + probe_step * vec2(x, y);
        blocker += shadow_blockers(uv, layer, compare_depth, depth_span);
      }
    }
    float gap_world = blocker.x / max(blocker.y, 0.0001);
    float soft_world = gap_world * k_shadow_pcss_light_size_m /
                       (gap_world + k_shadow_pcss_light_size_m * 0.5);
    float soft =
        clamp(soft_world / texel_world, spread, k_shadow_pcss_max_spread_texels);
    // Give the contact width one vote so a sliver of a distant blocker
    // cannot widen the whole filter in one step.
    spread = mix(spread, soft, blocker.y / (blocker.y + 1.0));
  }
#endif

  const int radius = SOI_SHADOW_PCF_RADIUS;
  float step_texels = spread / float(radius);
  mat2 step_uv = k_shadow_grid * (step_texels * texel_uv);

  float lit = center;
  for (int y = -radius; y <= radius; ++y) {
    for (int x = -radius; x <= radius; ++x) {
      if (x != 0 || y != 0) {
        vec2 uv = projected.xy + step_uv * vec2(x, y);
        lit += shadow_light_at(uv, layer, compare_depth, in_far_atlas);
      }
    }
  }
  const int side = 2 * radius + 1;
  float filtered = lit / float(side * side);
  // Match the early return continuously as a scout grazes a shadow.
  return 1.0 - mix(estimate, filtered, smoothstep(0.001, 0.16, edge));
}

float directional_shadow_occlusion(vec3 world_position, vec3 normal, int lookup) {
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

  float shadow = sample_shadow_cascade(world_position, normal, cascade, lookup);
  if (cascade < cascade_count - 1) {
    float split = u_shadow_split_distances[cascade];
    float blend_width = max(split * u_shadow_bias.z, 0.001);
    float blend = smoothstep(split - blend_width, split, camera_distance);
    if (blend > 0.0) {
      float next_shadow =
          sample_shadow_cascade(world_position, normal, cascade + 1, lookup);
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
  return directional_shadow_occlusion(world_position, normal, k_shadow_soft);
}

float directional_shadow_amount(vec3 world_position, vec3 normal, int lookup) {
  float amount = directional_shadow_occlusion(world_position, normal, lookup) *
                 environment_shadow_strength();
  float cloud = environment_cloud_shadow_amount(world_position);
  amount = 1.0 - (1.0 - clamp(amount, 0.0, 1.0)) * (1.0 - cloud);
  return clamp(amount, 0.0, 1.0);
}

float directional_shadow_amount(vec3 world_position, vec3 normal) {
  return directional_shadow_amount(world_position, normal, k_shadow_soft);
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
