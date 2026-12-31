#version 330 core
#include "biome_palette.glsl"
#include "directional_shadows.glsl"
#include "environment_lighting.glsl"
#include "ground_readability.glsl"
#include "ground_shade.glsl"
#include "lamplight.glsl"
#include "local_lighting.glsl"
#include "road_edge.glsl"
#include "shrine_corruption.glsl"
#include "surface_detail.glsl"
#include "visibility_mask.glsl"

in vec3 v_normal;
in vec2 v_tex_coord;
in vec3 v_world_pos;

uniform vec3 u_color;
uniform int u_surface_kind;
uniform int u_ground_type;
uniform vec3 u_verge_grass;
uniform vec3 u_verge_soil;
uniform vec3 u_camera_pos;
uniform float u_snow_coverage;
uniform vec3 u_snow_color;
uniform sampler2D u_cover_tex;
uniform int u_has_cover_tex;
uniform vec2 u_cover_uv_scale;
uniform vec2 u_cover_uv_offset;

out vec4 frag_color;

float saturate_val(float x) {
  return clamp(x, 0.0, 1.0);
}

float hash_2d(vec2 p) {
  vec3 p3 = fract(vec3(p.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}

float noise_2d(vec2 p) {
  vec2 i = floor(p);
  vec2 f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  float a = hash_2d(i);
  float b = hash_2d(i + vec2(1.0, 0.0));
  float c = hash_2d(i + vec2(0.0, 1.0));
  float d = hash_2d(i + vec2(1.0, 1.0));
  return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm_2d(vec2 p) {
  float v = 0.0, a = 0.5;
  for (int i = 0; i < SOI_TERRAIN_NOISE_OCTAVES; ++i) {
    v += a * noise_2d(p);
    p *= 2.0;
    a *= 0.5;
  }
  return v;
}

vec2 hash_2d_vec(vec2 p) {
  float n = sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123;
  return fract(vec2(n, n * 1.2154));
}

// Keep the directions to the two closest seeds. Their difference gives
// the slope of a stone joint, even when it is narrower than one pixel.
vec3 worley_f(vec2 p, out vec2 radial, out vec2 joint) {
  vec2 n = floor(p);
  vec2 f = fract(p);
  float f1 = 1e9;
  float f2 = 1e9;
  vec2 nearest_cell = vec2(0.0);
  vec2 first = vec2(0.0);
  vec2 second = vec2(0.0);
  for (int j = -1; j <= 1; ++j) {
    for (int i = -1; i <= 1; ++i) {
      vec2 g = vec2(float(i), float(j));
      vec2 o = hash_2d_vec(n + g);
      vec2 r = (g + o) - f;
      float d = dot(r, r);
      if (d < f1) {
        second = first;
        first = r;
        f2 = f1;
        f1 = d;
        nearest_cell = n + g;
      } else if (d < f2) {
        second = r;
        f2 = d;
      }
    }
  }
  vec2 distance_pair = sqrt(vec2(f1, f2));
  radial = -first / max(distance_pair.x, 0.0001);
  joint = -second / max(distance_pair.y, 0.0001) - radial;
  return vec3(distance_pair, hash_2d(nearest_cell + 71.3));
}

// Keep the height and slope of a rounded pebble on the same filtered profile.
float road_pebble(float distance_to_seed,
                  vec2 radial,
                  float pixel,
                  float frequency,
                  float radius,
                  float height,
                  out vec2 slope) {
  float footprint = pixel * frequency;
  float resolved = 1.0 - smoothstep(0.10, 0.35, footprint);
  float width = 0.09 + footprint;
  float t = clamp((distance_to_seed - radius) / width + 0.5, 0.0, 1.0);
  slope = -radial * (frequency * height * 6.0 * t * (1.0 - t) / width) * resolved;
  return (1.0 - t * t * (3.0 - 2.0 * t)) * resolved;
}

vec3 road_relief_normal(vec3 position, vec3 normal, float height) {

  vec3 dpdx = dFdx(position);
  vec3 dpdy = dFdy(position);
  vec3 tangent_x = cross(dpdy, normal);
  vec3 tangent_y = cross(normal, dpdx);
  float determinant = dot(dpdx, tangent_x);
  vec3 gradient = dFdx(height) * tangent_x + dFdy(height) * tangent_y;
  float inverse_determinant = sign(determinant) / max(abs(determinant), 1e-8);
  return normalize(normal - gradient * inverse_determinant);
}

struct RoadEdge {
  // How far the grass reaches in here, in long patches.
  float bank;
  float noise;
  // How much of the road there is.
  float cover;
};

// `inside` runs from 0 at the rim to 1 where the strip along it ends.
RoadEdge road_edge(vec2 uv, float pixel, float inside) {
  RoadEdge edge;
  edge.noise = fbm_2d(uv * 0.42 + vec2(19.0, -7.0)) - 0.5;
  float tufts = noise_2d(uv * 2.3 + vec2(-5.0, 9.0)) - 0.5;
  float blades = noise_2d(uv * 7.5 + vec2(13.0, -21.0)) - 0.5;
  float resolved = 1.0 - smoothstep(0.10, 0.45, pixel);
  // Long patches of encroaching grass break up the two parallel shoulders.
  edge.bank = noise_2d(uv * 0.075 + vec2(41.0, -9.0)) - 0.5;
  float verge_shift = edge.bank * (u_surface_kind == 2 ? 0.16 : 0.48);
  float reach = clamp(0.34 + verge_shift + edge.noise * 0.70 + tufts * 0.30 +
                          blades * 0.20 * resolved,
                      0.08,
                      k_paved_edge_reach);
#if SOI_SURFACE_DETAIL
  // A country road ends where the clumps of the meadow stand.
  if (u_surface_kind != 2) {
    float clump = texture(u_surface_textures, vec3(uv / 8.6, k_surface_meadow)).a;
    reach = clamp(reach + (clump - 0.28) * 1.1, 0.06, k_road_edge_reach);
  }
#endif
  edge.cover =
      smoothstep(reach - k_road_edge_softness, reach + k_road_edge_softness, inside) *
      smoothstep(0.0, 0.10, inside);
  return edge;
}

void main() {
  vec2 uv = v_world_pos.xz;
  float across = clamp(v_tex_coord.x, 0.0, 1.0);

  float boundary = clamp(v_tex_coord.y, 0.0, 1.0);
  float pixel = max(length(dFdx(uv)), length(dFdy(uv)));
  RoadEdge edge = road_edge(uv, pixel, boundary);
  float edge_distance = boundary * 0.5;

  float broad = fbm_2d(uv * 0.055 + vec2(7.0, 13.0));
  float medium = fbm_2d(uv * 0.34 + vec2(-11.0, 3.0));
  float grain = noise_2d(uv * 3.7 + vec2(29.0, -17.0));
  float road_age = fbm_2d(uv * 0.018 + vec2(-37.0, 23.0));
  float rut_wander = edge.bank * (u_surface_kind == 2 ? 0.035 : 0.12);
  float rut_left = 1.0 - smoothstep(0.030, 0.090, abs(across - (0.31 + rut_wander)));
  float rut_right = 1.0 - smoothstep(0.030, 0.090, abs(across - (0.69 + rut_wander)));
  float ruts = max(rut_left, rut_right);
  float traveled = smoothstep(0.24, 0.68, broad * 0.70 + medium * 0.30);
  ruts *= mix(0.35, 1.0, traveled);
  float center_wear = 1.0 - smoothstep(0.08, 0.48, abs(across - 0.5 - rut_wander));

  vec3 base_color;
  float h;
  float base_height;
  vec2 detail_slope;
  vec2 radial;
  vec2 joint;
  float ao;
  float material_roughness;

  if (u_surface_kind == 2) {
    // Roman paving: polygonal slabs a good stride across, large enough to be read from
    // the commander's height.
    const float k_slabs_per_metre = 1.45;
    vec2 stone_warp = vec2(noise_2d(uv * 0.17 + vec2(17.0, -31.0)),
                           noise_2d(uv * 0.17 + vec2(-43.0, 11.0))) -
                      0.5;
    vec2 stone_uv = uv * k_slabs_per_metre + stone_warp * 0.42;
    vec3 worley_result = worley_f(stone_uv, radial, joint);
    float edge_metric = worley_result.y - worley_result.x;
    float footprint = pixel * k_slabs_per_metre;
    float resolved = 1.0 - smoothstep(0.20, 0.70, footprint);
    float edge_aa = 0.024 + 0.5 * (abs(dot(joint, dFdx(stone_uv))) +
                                   abs(dot(joint, dFdy(stone_uv))));
    // Integrate both sides of the recessed joint. Its slope cancels
    // when the pixel straddles the middle of a crack.
    vec2 t = clamp(
        0.5 + (vec2(edge_metric, -edge_metric) - 0.050) / (2.0 * edge_aa), 0.0, 1.0);
    vec2 ramp = t * t * (3.0 - 2.0 * t);
    float stone_mask = mix(0.91, ramp.x + ramp.y, resolved);
    float mortar_mask = 1.0 - stone_mask;
    float stone_variation = (worley_result.z - 0.5) * 0.34 * resolved +
                            (broad - 0.5) * 0.09 + (grain - 0.5) * 0.055 * resolved;
    vec3 mineral = mix(vec3(0.95, 0.98, 1.02),
                       vec3(1.09, 1.04, 0.94),
                       worley_result.z * resolved + 0.5 * (1.0 - resolved));
    vec3 stone_color = u_color * mineral * (1.01 + stone_variation);
    vec3 mortar_color = mix(u_color * 0.60, vec3(0.27, 0.24, 0.17), 0.30);
    base_color = mix(mortar_color, stone_color, stone_mask);
    float verge = 1.0 - smoothstep(0.07, 0.30, edge_distance);
    float settled_soil = verge * smoothstep(0.38, 0.67, medium) * mortar_mask;
    base_color = mix(base_color, vec3(0.28, 0.29, 0.18), settled_soil * 0.42);
    base_color *= 1.0 + center_wear * traveled * 0.045;
    // Traffic polishes exposed stones while the recessed joints stay rough.
    float crown = smoothstep(0.08, 0.36, edge_metric) * resolved;
    float foot_wear = crown * center_wear * (1.0 - verge);
    float polish = stone_mask * max(ruts, 0.60 * foot_wear) * mix(0.55, 1.0, traveled);
    // Worn tops catch the daylight. The shoulders keep their quarry colour.
    base_color *= 1.0 + 0.055 * foot_wear;
    ao = mix(0.92, 1.0, stone_mask);
    base_height = (grain - 0.5) * 0.004;
    h = (base_height * stone_mask - mortar_mask * 0.010) * resolved;
    h *= 1.0 - 0.45 * polish;
    vec2 slope = 3.0 * t * (1.0 - t) / edge_aa;
    detail_slope = joint * (slope.x - slope.y) * k_slabs_per_metre * 0.014 *
                   (1.0 - 0.45 * polish) * resolved;
    material_roughness = 0.86 - 0.21 * polish;
  } else if (u_surface_kind == 1) {
    vec3 dry_earth = u_color * 1.02;
    vec3 compressed_earth = u_color * 0.78;
    float compacted = clamp(ruts * 0.48 + center_wear * 0.10, 0.0, 1.0);
    base_color = mix(dry_earth, compressed_earth, compacted);

    vec3 gravel_cells = worley_f(uv * 6.2 + vec2(-11.0, 6.0), radial, joint);
    float gravel =
        road_pebble(gravel_cells.x, radial, pixel, 6.2, 0.145, 0.008, detail_slope);
    base_color =
        mix(base_color, u_color * (0.90 + gravel_cells.z * 0.38), gravel * 0.65);
    base_color *= 0.88 + broad * 0.12 + medium * 0.07;

    base_height = (medium - 0.5) * 0.035;
    h = base_height + gravel * 0.008;
    ao = 0.92 - ruts * 0.11 - (1.0 - medium) * 0.06;
    material_roughness = 0.97;
  } else {

    vec3 aggregate_cells = worley_f(uv * 7.5 + vec2(3.0, -8.0), radial, joint);
    float aggregate =
        road_pebble(aggregate_cells.x, radial, pixel, 7.5, 0.125, 0.006, detail_slope);
    float aggregate_tone = (aggregate_cells.z - 0.5) * 0.18;
    float wear = center_wear * smoothstep(0.30, 0.68, broad);
    float shoulder = 1.0 - smoothstep(0.055, 0.20, edge_distance);
    vec3 joint_earth = u_color * (0.91 + (broad - 0.5) * 0.16 + (medium - 0.5) * 0.10);
    vec3 packed_stone = mix(u_color * 1.06, vec3(0.43, 0.39, 0.31), 0.14) *
                        (0.94 + aggregate_tone + (medium - 0.5) * 0.07);
    base_color = mix(joint_earth, packed_stone, aggregate);
    base_color *= 1.0 - wear * 0.045 - shoulder * 0.06;
    float rut_track = ruts * mix(0.55, 1.0, traveled);
    base_color = mix(base_color, u_color * vec3(0.78, 0.75, 0.70), rut_track * 0.42);
    float crown = 1.0 - smoothstep(0.05, 0.14, abs(across - 0.5 - rut_wander));
    float crown_grass =
        crown * smoothstep(0.52, 0.80, medium) * (1.0 - traveled * 0.65);
    vec3 verge = biome_grass_color(u_verge_grass, u_ground_type, broad, 1.0);
    base_color = mix(base_color, verge, crown_grass * 0.34);
    float dust_patch = smoothstep(0.50, 0.78, broad * 0.6 + road_age * 0.4);
    base_color *= 0.94 + dust_patch * 0.12;
    base_height = (medium - 0.5) * 0.025;
    h = base_height + aggregate * 0.006;
    ao = 0.97 - ruts * 0.04 - shoulder * 0.025;
    material_roughness = 0.94;
  }

  float ground_detail =
      mix(1.0, 0.40, ground_tactical_distance(length(u_camera_pos - v_world_pos)));
  vec3 distant_color =
      u_color * (0.86 + broad * 0.16 + (road_age - 0.5) * 0.18) * (1.0 - ruts * 0.12);
  base_color = mix(distant_color, base_color, ground_detail);
  ao = mix(1.0, ao, ground_detail);
  h *= ground_detail;

  float shoulder_grit =
      1.0 - smoothstep(0.045, 0.19, edge_distance + edge.noise * 0.025);
  vec3 shoulder_color = mix(base_color * 1.04, u_verge_soil, 0.42);
  base_color = mix(base_color, shoulder_color, shoulder_grit * (0.55 + 0.35 * medium));
  base_color *= 0.93 + (road_age - 0.5) * 0.20;
  base_color *= 1.0 - ruts * mix(0.025, 0.075, environment_wetness());

  float snow_cover = clamp(u_snow_coverage, 0.0, 1.0);
  float snow_on_road = 0.0;
  if (snow_cover > 0.01) {
    float drift_field = fbm_2d(uv * 0.21 + vec2(5.0, -3.0));
    float snow_speck = noise_2d(uv * 2.3 + vec2(-7.0, 11.0));
    float snow_packing =
        snow_cover * (0.62 + 0.38 * smoothstep(0.30, 0.72, drift_field));
    snow_packing *= 1.0 - ruts * 0.80 * mix(0.55, 1.0, traveled) - center_wear * 0.18;
    float drifted_shoulder =
        1.0 - smoothstep(0.08, 0.36, edge_distance + (drift_field - 0.5) * 0.22);
    vec3 trodden_snow = mix(u_snow_color * vec3(0.78, 0.79, 0.82),
                            base_color,
                            0.22 + 0.10 * (1.0 - snow_speck));
    base_color = mix(base_color, trodden_snow, clamp(snow_packing, 0.0, 0.92));
    snow_on_road = clamp(max(snow_packing, drifted_shoulder * snow_cover), 0.0, 1.0);
    base_color = mix(base_color,
                     u_snow_color * (0.95 + snow_speck * 0.05),
                     clamp(drifted_shoulder * snow_cover, 0.0, 1.0));
  }

  vec3 n_geom = normalize(v_normal);
  // Differentiate only the continuous height field. Taking derivatives of
  // a filtered height would also differentiate the pixel footprint.
  vec3 n_final = road_relief_normal(v_world_pos, n_geom, base_height);
  vec3 slope = vec3(detail_slope.x, 0.0, detail_slope.y);
  slope -= n_geom * dot(n_geom, slope);
  slope /= max(1.0, length(slope) / 0.65);
  n_final = normalize(mix(n_geom, n_final - slope, ground_detail));
#if SOI_SURFACE_DETAIL
  bool paved = u_surface_kind == 2;
  SoiSurface surface = soi_lay_surface(soi_place(v_world_pos),
                                       n_final,
                                       paved ? k_surface_plaster : k_surface_earth,
                                       paved ? 0.9 : 3.1,
                                       paved ? 1.6 : 1.1);
  surface = soi_blend_surface(surface, soi_plain_surface(n_final), snow_on_road * 0.85);
  n_final = surface.normal;
  base_color *= surface.tone;
  ao *= mix(1.0, soi_surface_cavity(surface, 0.35), paved ? 1.0 : 0.6);
#endif

  vec3 light_dir = environment_primary_direction();
  vec3 view_dir = normalize(u_camera_pos - v_world_pos);

  float steep = saturate_val(1.0 - dot(n_geom, n_final));
  float wetness = environment_wetness() * (1.0 - snow_on_road * 0.85);
  float puddle_field = noise_2d(uv * 0.55 + vec2(13.0, 5.0)) * 0.6 +
                       noise_2d(uv * 1.7 + vec2(-3.0, 21.0)) * 0.4;
  float hollow = clamp(-h * 14.0 + ruts * 0.55, 0.0, 1.0);
  float puddle = smoothstep(0.62, 0.80, puddle_field + hollow * 0.20) * wetness;
  float damp = wetness * (0.55 + 0.45 * hollow);
  base_color *= 1.0 - damp * 0.34 - puddle * 0.30;
  vec3 n_wet = normalize(mix(n_final, n_geom, puddle * 0.92));
  float roughness =
      clamp(material_roughness + steep * 0.08 - damp * 0.30 - puddle * 0.45, 0.10, 1.0);
  float f0 = mix(0.03, 0.05, wetness);

  float spec = soi_wet_highlight(n_wet, view_dir, light_dir, roughness, f0);

  float corruption = sample_shrine_corruption(v_world_pos.xz);
  if (corruption > 0.004) {
    float stone = dot(base_color, vec3(0.299, 0.587, 0.114));
    vec3 ashen = mix(vec3(0.088, 0.082, 0.096), vec3(0.200, 0.192, 0.186), stone * 1.4);
    base_color = mix(base_color, ashen, smoothstep(0.06, 0.82, corruption) * 0.88);
  }

  vec3 lit_color = base_color * soi_surface_lighting_scaled(n_final, 0.65) * ao;
  lit_color += environment_primary_color() * environment_primary_intensity() * spec *
               (0.20 + damp * 0.45 + puddle * 0.9);
  lit_color += environment_sky_color() * puddle * 0.10;

  float grime = (1.0 - ao) * 0.14 * (0.8 + 0.2 * noise_2d(uv * 6.0));
  float gray = dot(lit_color, vec3(0.299, 0.587, 0.114));
  lit_color = mix(lit_color, vec3(gray * 0.85), grime);

  lit_color = apply_visibility_world_shading(lit_color, v_world_pos.xz);

  lit_color = apply_directional_shadow(lit_color, v_world_pos, v_normal);
  lit_color *= ground_daylight_gain(ground_open_light());
  lit_color += base_color * ao * local_lighting(v_world_pos, normalize(v_normal));
  // A street takes the same lamps as the paving on either side of it.
  if (u_has_cover_tex == 1 && soi_lamp_hour() > 0.0) {
    float lamp_ground = soi_lamp_ground(
        texture(u_cover_tex, v_world_pos.xz * u_cover_uv_scale + u_cover_uv_offset));
    lamp_ground *= soi_unblighted(corruption);
    if (lamp_ground > 0.01) {
      vec3 lamps = soi_lamplight(v_world_pos, n_final, v_world_pos.y);
      lamps *= base_color * ao * (lamp_ground * k_lamp_ground_gain);
      VisibilityMask mask = visibility_mask_fetch(v_world_pos.xz);
      lamps *= mix(k_visibility_unseen_shade, vec3(1.0), visibility_unseen_blend(mask));
      if (visibility_mask_active()) {
        lamps *= mix(u_explored_alpha, 1.0, visibility_live_weight(mask));
      }
      lit_color += lamps;
    }
  }
  frag_color = vec4(lit_color, edge.cover);
}
