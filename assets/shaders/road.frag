#version 330 core
#include "biome_palette.glsl"
#include "directional_shadows.glsl"
#include "environment_lighting.glsl"
#include "ground_readability.glsl"
#include "ground_shade.glsl"
#include "lamplight.glsl"
#include "local_lighting.glsl"
#include "shrine_corruption.glsl"
#include "surface_detail.glsl"
#include "visibility_mask.glsl"

in vec3 v_normal;
in vec2 v_tex_coord;
in vec3 v_world_pos;

uniform vec3 u_color;
uniform float u_alpha;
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

const float PI = 3.14159265359;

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

vec3 worley_f(vec2 p) {
  vec2 n = floor(p);
  vec2 f = fract(p);
  float f1 = 1e9;
  float f2 = 1e9;
  vec2 nearest_cell = vec2(0.0);
  for (int j = -1; j <= 1; ++j) {
    for (int i = -1; i <= 1; ++i) {
      vec2 g = vec2(float(i), float(j));
      vec2 o = hash_2d_vec(n + g);
      vec2 r = (g + o) - f;
      float d = dot(r, r);
      if (d < f1) {
        f2 = f1;
        f1 = d;
        nearest_cell = n + g;
      } else if (d < f2) {
        f2 = d;
      }
    }
  }
  return vec3(sqrt(f1), sqrt(f2), hash_2d(nearest_cell + 71.3));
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

float fresnel_schlick(float cos_theta, float f0) {
  return f0 + (1.0 - f0) * pow(1.0 - cos_theta, 5.0);
}

float ggx_specular(vec3 n_vec, vec3 v_vec, vec3 l_vec, float rough, float f0) {
  vec3 h_vec = normalize(v_vec + l_vec);
  float n_dot_v = max(dot(n_vec, v_vec), 0.0);
  float n_dot_l = max(dot(n_vec, l_vec), 0.0);
  float n_dot_h = max(dot(n_vec, h_vec), 0.0);
  float v_dot_h = max(dot(v_vec, h_vec), 0.0);

  float a = max(rough * rough, 0.001);
  float a2 = a * a;
  float denom = (n_dot_h * n_dot_h * (a2 - 1.0) + 1.0);
  float d_val = a2 / max(PI * denom * denom, 1e-4);

  float k = (a + 1.0);
  k = (k * k) * 0.125;
  float g_v = n_dot_v / (n_dot_v * (1.0 - k) + k);
  float g_l = n_dot_l / (n_dot_l * (1.0 - k) + k);
  float g_val = g_v * g_l;

  float f_val = fresnel_schlick(v_dot_h, f0);
  return (d_val * g_val * f_val) / max(4.0 * n_dot_v * n_dot_l, 1e-4);
}

void main() {
  vec2 uv = v_world_pos.xz;
  float across = clamp(v_tex_coord.x, 0.0, 1.0);

  float boundary = clamp(v_tex_coord.y, 0.0, 1.0);
  float edge_noise = fbm_2d(uv * 0.42 + vec2(19.0, -7.0)) - 0.5;
  float edge_tufts = noise_2d(uv * 2.3 + vec2(-5.0, 9.0)) - 0.5;
  float edge_blades = noise_2d(uv * 7.5 + vec2(13.0, -21.0)) - 0.5;
  float edge_resolved =
      1.0 - smoothstep(0.10, 0.45, max(length(dFdx(uv)), length(dFdy(uv))));
  // Long patches of encroaching grass break up the two parallel shoulders.
  float bank = noise_2d(uv * 0.075 + vec2(41.0, -9.0)) - 0.5;
  float verge_shift = bank * (u_surface_kind == 2 ? 0.16 : 0.48);
  float edge_threshold =
      clamp(0.34 + verge_shift + edge_noise * 0.70 + edge_tufts * 0.30 +
                edge_blades * 0.20 * edge_resolved,
            0.08,
            0.74);
  float edge_alpha =
      smoothstep(edge_threshold - 0.085, edge_threshold + 0.085, boundary) *
      smoothstep(0.0, 0.10, boundary);
  float edge_distance = boundary * 0.5;

  float broad = fbm_2d(uv * 0.055 + vec2(7.0, 13.0));
  float medium = fbm_2d(uv * 0.34 + vec2(-11.0, 3.0));
  float grain = noise_2d(uv * 3.7 + vec2(29.0, -17.0));
  float road_age = fbm_2d(uv * 0.018 + vec2(-37.0, 23.0));
  float rut_wander = bank * (u_surface_kind == 2 ? 0.035 : 0.12);
  float rut_left = 1.0 - smoothstep(0.030, 0.090, abs(across - (0.31 + rut_wander)));
  float rut_right = 1.0 - smoothstep(0.030, 0.090, abs(across - (0.69 + rut_wander)));
  float ruts = max(rut_left, rut_right);
  float traveled = smoothstep(0.24, 0.68, broad * 0.70 + medium * 0.30);
  ruts *= mix(0.35, 1.0, traveled);
  float center_wear = 1.0 - smoothstep(0.08, 0.48, abs(across - 0.5 - rut_wander));

  vec3 base_color;
  float h;
  float ao;
  float material_roughness;

  if (u_surface_kind == 2) {
    vec2 stone_warp = vec2(noise_2d(uv * 0.17 + vec2(17.0, -31.0)),
                           noise_2d(uv * 0.17 + vec2(-43.0, 11.0))) -
                      0.5;
    vec2 stone_uv = uv * 3.8 + stone_warp * 0.42;
    vec3 worley_result = worley_f(stone_uv);
    float edge_metric = worley_result.y - worley_result.x;
    float edge_aa = max(fwidth(edge_metric) * 0.75, 0.008);
    float footprint = max(length(dFdx(stone_uv)), length(dFdy(stone_uv)));
    float resolved = 1.0 - smoothstep(0.28, 0.85, footprint);
    float stone_mask = smoothstep(0.012 - edge_aa, 0.060 + edge_aa, edge_metric);
    stone_mask = mix(0.91, stone_mask, resolved);
    float mortar_mask = 1.0 - stone_mask;
    float stone_variation = (worley_result.z - 0.5) * 0.28 * resolved +
                            (broad - 0.5) * 0.09 + (grain - 0.5) * 0.055 * resolved;
    vec3 mineral = mix(vec3(0.95, 0.98, 1.02),
                       vec3(1.09, 1.04, 0.94),
                       worley_result.z * resolved + 0.5 * (1.0 - resolved));
    vec3 stone_color = u_color * mineral * (1.01 + stone_variation);
    vec3 mortar_color = mix(u_color * 0.81, vec3(0.32, 0.28, 0.21), 0.22);
    base_color = mix(mortar_color, stone_color, stone_mask);
    float verge = 1.0 - smoothstep(0.07, 0.30, edge_distance);
    float settled_soil = verge * smoothstep(0.38, 0.67, medium) * mortar_mask;
    base_color = mix(base_color, vec3(0.28, 0.29, 0.18), settled_soil * 0.42);
    base_color *= 1.0 + center_wear * traveled * 0.045;
    // Traffic polishes exposed stones while the recessed joints stay rough.
    float polish = stone_mask * ruts * mix(0.55, 1.0, traveled);
    ao = mix(0.92, 1.0, stone_mask);
    h = ((grain - 0.5) * 0.004 * stone_mask - mortar_mask * 0.010) * resolved;
    h *= 1.0 - 0.45 * polish;
    material_roughness = 0.86 - 0.21 * polish;
  } else if (u_surface_kind == 1) {
    vec3 dry_earth = u_color * 1.02;
    vec3 compressed_earth = u_color * 0.78;
    float compacted = clamp(ruts * 0.48 + center_wear * 0.10, 0.0, 1.0);
    base_color = mix(dry_earth, compressed_earth, compacted);

    vec3 gravel_cells = worley_f(uv * 6.2 + vec2(-11.0, 6.0));
    float gravel_aa = max(fwidth(gravel_cells.x), 0.01);
    float gravel = 1.0 - smoothstep(0.10 - gravel_aa, 0.19 + gravel_aa, gravel_cells.x);
    gravel *= 1.0 - smoothstep(0.10, 0.32, gravel_aa);
    base_color =
        mix(base_color, u_color * (0.90 + gravel_cells.z * 0.38), gravel * 0.65);
    base_color *= 0.88 + broad * 0.12 + medium * 0.07;

    h = (medium - 0.5) * 0.035 + gravel * 0.008;
    ao = 0.92 - ruts * 0.11 - (1.0 - medium) * 0.06;
    material_roughness = 0.97;
  } else {

    vec3 aggregate_cells = worley_f(uv * 7.5 + vec2(3.0, -8.0));
    float aggregate_aa = max(fwidth(aggregate_cells.x), 0.01);
    float aggregate =
        1.0 - smoothstep(0.08 - aggregate_aa, 0.17 + aggregate_aa, aggregate_cells.x);
    aggregate *= 1.0 - smoothstep(0.10, 0.32, aggregate_aa);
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
    h = (medium - 0.5) * 0.025 + aggregate * 0.006;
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
      1.0 - smoothstep(0.045, 0.19, edge_distance + edge_noise * 0.025);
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
  vec3 n_final = road_relief_normal(v_world_pos, n_geom, h);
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

  float spec = ggx_specular(n_wet, view_dir, light_dir, roughness, f0);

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
  frag_color = vec4(lit_color, u_alpha * edge_alpha);
}
