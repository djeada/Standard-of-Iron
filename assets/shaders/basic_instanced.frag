#version 330 core
#include "basin_water.glsl"
#include "directional_shadows.glsl"
#include "environment_lighting.glsl"
#include "frame_data.glsl"
#include "lamplight.glsl"
#include "lens_line.glsl"
#include "local_lighting.glsl"
#include "material_detail.glsl"

in vec3 v_normal;
in vec2 v_tex_coord;
in vec3 v_world_pos;
flat in vec3 v_instance_color;
flat in float v_instance_alpha;
flat in int v_material_id;
flat in float v_ground_height;
flat in vec4 v_instance_tint;

uniform sampler2D u_texture;
uniform bool u_use_texture;

out vec4 frag_color;

const float k_plinth_height = 0.90;
const float k_plinth_strength = 0.65;
const vec3 k_plinth_tint = vec3(0.66, 0.60, 0.52);
const vec3 k_lamplight_spill = vec3(1.25, 0.72, 0.28);
const float k_lamp_wall_gain = 2.2;
const float k_street_bounce_gain = 2.4;

const float k_roof_tone_low = 0.74;
const vec3 k_roof_tone_old = vec3(0.97, 0.90, 0.86);

const float k_roof_colour_low = 0.45;
const vec3 k_roof_faded = vec3(1.10, 1.00, 0.88);

#if SOI_QUALITY_TIER > SOI_TIER_LOW
// Limewash wears at the height people pass and lean: it scuffs grey, and in places
// the coat has come off and the rubble it was laid on shows, with a lip at the edge.
vec3 soi_worn_limewash(
    vec3 color, inout SoiSurface surface, SoiPlace at, vec3 normal, float storey) {
  vec2 face = soi_surface_lattice(v_world_pos, normal);
  float reach = 1.0 - smoothstep(0.7, 2.6, storey);
  float flake = soi_detail_coarse(face * 0.85) * 0.52 +
                soi_detail_mid(face * 3.4) * 0.34 + soi_detail_fine(face * 9.0) * 0.14;
  float edge = mix(0.82, 0.66, reach);
  // A chipped edge can be thinner than a pixel on a receding wall.
  float pixel = max(length(at.dx), length(at.dy));
  float soft = min(0.10, pixel * 0.85);
  float gone = smoothstep(edge - soft, edge + 0.018 + soft, flake);
  float lip = smoothstep(edge - 0.030 - soft, edge + soft, flake) * (1.0 - gone) *
              (1.0 - smoothstep(0.01, 0.06, pixel));
  float scuff = reach * smoothstep(0.40, 0.75, soi_detail_mid(face * vec2(0.9, 2.2)));

  color *= mix(vec3(1.0), vec3(0.84, 0.81, 0.76), scuff);
  color *= 1.0 + 0.07 * lip;
  if (gone <= 0.0) {
    return color;
  }
  SoiSurface rubble = soi_lay_surface(at, normal, k_surface_rubble, 1.3, 1.1);
  surface = soi_blend_surface(surface, rubble, gone);
  float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
  vec3 stone = mix(color, luma * vec3(1.06, 0.99, 0.87), 0.55) * 0.86;
  return mix(color, stone, gone);
}
#endif

float soi_resolve_ghost_alpha(float alpha) {
#ifdef SOI_OPAQUE_ONLY
  return alpha;
#else
  const float bayer[16] = float[16](0.0,
                                    8.0,
                                    2.0,
                                    10.0,
                                    12.0,
                                    4.0,
                                    14.0,
                                    6.0,
                                    3.0,
                                    11.0,
                                    1.0,
                                    9.0,
                                    15.0,
                                    7.0,
                                    13.0,
                                    5.0);
  ivec2 cell = ivec2(gl_FragCoord.xy) & ivec2(3);
  bool thinned =
      alpha > 1.0 && (bayer[cell.x + cell.y * 4] + 0.5) / 16.0 >= alpha - 1.0;
  if (thinned || soi_lens_hides(v_world_pos)) {
    discard;
  }
  return min(alpha, 1.0);
#endif
}

void main() {
  vec3 color = v_instance_color;
  if (u_use_texture) {
    color *= texture(u_texture, v_tex_coord).rgb;
  }

  vec3 normal = normalize(v_normal);
  int soi_material = v_material_id % 10;
  bool limewashed = soi_material == k_material_limewash;
  if (limewashed) {
    soi_material = k_material_mineral;
  }
  int soi_damage_tier = v_material_id / 10;
  if (soi_material == k_material_water) {
    vec3 view_dir = normalize(u_camera_pos - v_world_pos);
    vec4 water = basin_water(v_world_pos, normal, view_dir, v_tex_coord, color);
#if SOI_QUALITY_TIER > SOI_TIER_LOW
    float shade = directional_shadow_amount(v_world_pos, normal);
    water.rgb = mix(water.rgb, water.rgb * environment_shadow_tint(), shade);
#endif
    water.rgb += color * local_lighting(v_world_pos, normal);
    frag_color = vec4(water.rgb, soi_resolve_ghost_alpha(v_instance_alpha));
#ifdef SOI_OPAQUE_ONLY
    // As in river.frag: what is more than opaque mirrors the scene.
    frag_color.a = 1.0 + water.a;
#endif
    return;
  }
  vec3 surface_normal = normal;
  float storey = v_world_pos.y - v_ground_height;
#if SOI_QUALITY_TIER > SOI_TIER_LOW
  SoiPlace place = soi_place(v_world_pos);
  SoiSurface surface = soi_material_surface(
      place, normal, limewashed ? k_material_limewash : soi_material, v_tex_coord);
#endif
  float tint_luma = dot(color, vec3(0.299, 0.587, 0.114));
  float tint_chroma =
      max(color.r, max(color.g, color.b)) - min(color.r, min(color.g, color.b));
  float plaster =
      smoothstep(0.55, 0.70, tint_luma) * (1.0 - smoothstep(0.10, 0.22, tint_chroma));
  if (soi_material == k_material_mineral || soi_material == k_material_ceramic) {
    color *= mix(vec3(1.0), v_instance_tint.rgb, plaster);
  }

  // Ochre walls and shaded limestone can be as red as tile. Keep the roof's
  // firing and age off the masonry, especially where two arcade bays meet.
  if (soi_material == k_material_ceramic) {
    float terracotta = smoothstep(0.18, 0.30, color.r - color.b) *
                       (1.0 - smoothstep(0.62, 0.80, tint_luma));
#if SOI_QUALITY_TIER == SOI_TIER_LOW
    color *= mix(1.0, v_instance_tint.a, terracotta);
#else
    float roof_fresh = smoothstep(k_roof_tone_low, 1.0, v_instance_tint.a);
    vec3 roof_tone = mix(k_roof_tone_old, vec3(1.0), roof_fresh) * v_instance_tint.a;

    float roof_age =
        abs(v_instance_tint.a - 1.0) > 1e-4 ? fract(v_instance_tint.a * 53.7) : 1.0;
    float roof_luma = dot(color, vec3(0.299, 0.587, 0.114));
    vec3 roof_color = mix(
        vec3(roof_luma) * k_roof_faded, color, mix(k_roof_colour_low, 1.0, roof_age));
    color = mix(color, roof_color * roof_tone, terracotta);
    if (u_has_material_detail) {
      // Broad patches cross tile boundaries and remain stable during flyovers.
      float firing = soi_detail_coarse(v_world_pos.xz * 0.38);
      vec3 clay = mix(vec3(0.88, 0.83, 0.80), vec3(1.05, 1.09, 1.12), firing);
      color *= mix(vec3(1.0), clay, terracotta * abs(surface_normal.y));
    }
#endif
  }
#if SOI_QUALITY_TIER > SOI_TIER_LOW
  color = soi_material_variation(
      color, v_world_pos, surface_normal, soi_material, v_tex_coord);
#endif
  float wall_face = 1.0 - smoothstep(0.55, 0.90, abs(surface_normal.y));
#if SOI_QUALITY_TIER > SOI_TIER_LOW
  if (limewashed && u_has_material_detail) {
    if (wall_face > 0.5) {
      color = soi_worn_limewash(color, surface, place, surface_normal, storey);
    }
  }
  normal = surface.normal;
  color *= surface.tone * soi_surface_cavity(surface, 0.45);
#endif
  color = soi_apply_damage_soot(color, v_world_pos, soi_damage_tier);

#if SOI_QUALITY_TIER == SOI_TIER_LOW
  const float damp_line = 0.14;
#else
  float damp_line =
      u_has_material_detail ? soi_detail_coarse(v_world_pos.xz * 1.7) * 0.28 : 0.14;
#endif
  float plinth = 1.0 - smoothstep(0.0, k_plinth_height, storey - damp_line);
  if (soi_material == k_material_mineral || soi_material == k_material_wood ||
      soi_material == k_material_ceramic) {
    color = mix(color, color * k_plinth_tint, plinth * wall_face * k_plinth_strength);
  }

  float avg_color = (color.r + color.g + color.b) / 3.0;
  float wrap_amount = 0.04 + 0.12 * smoothstep(0.32, 0.48, avg_color) +
                      0.22 * smoothstep(0.55, 0.75, avg_color);
  // Preserve the shaded side of whitewashed walls in strong sunlight.
  if (soi_material == k_material_mineral) {
    wrap_amount *= 1.0 - 0.50 * plaster * wall_face;
  }
  if (soi_material == k_material_plant) {
    wrap_amount = 0.28;
    // FarmMesh stores light at the tips and in the ridges of bound straw in V.
    if (v_tex_coord.x < 0.0) {
      color *= mix(vec3(0.65, 0.60, 0.50), vec3(1.09, 1.09, 1.11), v_tex_coord.y);
    }
  }
  vec3 albedo = color;
  color *= environment_lighting(normal, wrap_amount);
#if SOI_QUALITY_TIER > SOI_TIER_LOW
  color += soi_material_response(albedo, normal, v_world_pos, soi_material);
  float shadow_amount = directional_shadow_amount(v_world_pos, surface_normal);
  color = mix(color, color * environment_shadow_tint(), shadow_amount);

  float unlit = max(shadow_amount, 1.0 - soi_wrapped_diffuse(normal));
  color += albedo * environment_sun_bounce() *
           (unlit * wall_face * k_street_bounce_gain * environment_exposure());

  // A low sun can leave a whole facade in shade. Resolve the height of
  // the sky above the street and keep a little warm reflection at the foot.
  float twilight = environment_low_sun_amount() * unlit;
  float sky_view = smoothstep(0.0, 3.2, storey);
  vec3 reflected = mix(environment_ground_bounce_color() * vec3(1.08, 0.92, 0.72),
                       environment_horizon_haze(),
                       sky_view);
  color += albedo * reflected * (0.24 * twilight * wall_face * environment_exposure());
#endif
  color += albedo * local_lighting(v_world_pos, normal);

#if SOI_QUALITY_TIER > SOI_TIER_LOW
  float evening = soi_lamp_hour();
  if (evening > 0.0) {
    // Street lamps wash the foot of the walls; the light dies under the eaves.
    float reach = 1.0 - smoothstep(1.4, 3.2, storey);
    color += albedo * soi_lamplight(v_world_pos, surface_normal, v_ground_height) *
             (reach * k_lamp_wall_gain);
    // The black behind a window or an open door is a room with a lamp in it, in most
    // houses. Wood, however dark, never is: posts and yards would light up as well.
    float room_void = soi_material == k_material_wood
                          ? 0.0
                          : 1.0 - smoothstep(0.112, 0.132, tint_luma);
    float opening = room_void * wall_face * smoothstep(0.35, 0.65, storey);
    if (opening > 0.0) {
      vec2 room = floor(v_world_pos.xz * 0.34) + floor(v_world_pos.y * 0.72) * 13.0;
      // Neighbouring rooms share an evening activity bias.
      float block = soi_lamp_hash(floor(v_world_pos.xz * 0.34 / 5.0));
      float occupied = step(soi_lamp_hash(room), mix(0.26, 0.77, block));
      float wake = smoothstep(0.0, 0.25, evening - 0.5 * soi_lamp_hash(room + 5.0));
      float flame = 0.90 + 0.10 * sin(environment_cloud_time() * 6.0 +
                                      soi_lamp_hash(room + 9.0) * 40.0);
      color += k_lamplight_spill * (opening * occupied * wake * flame);
    }
  }
#endif
  frag_color = vec4(color, soi_resolve_ghost_alpha(v_instance_alpha));
}
