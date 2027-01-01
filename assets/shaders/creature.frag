#version 330 core
#include "body_cuts.glsl"
#include "character_shading.glsl"
#include "character_surfaces.glsl"
#include "directional_shadows.glsl"
#include "dragon_hide.glsl"
#include "environment_lighting.glsl"
#include "local_lighting.glsl"
#include "noise.glsl"

in vec3 v_normal_ws;
in vec2 v_tex;
in vec3 v_pos_ws;
in vec3 v_pos_local;
in float v_body_height;
flat in vec3 v_color;
flat in float v_alpha;
flat in int v_material_id;
flat in int v_color_role;
flat in int v_role_color_count;
flat in vec3 v_team_color;
flat in vec4 v_wear_params;
flat in vec4 v_cuts;
flat in float v_team_emphasis;
flat in float v_eyelid_closure;
flat in float v_mouth_gap;
in float v_shadow;
flat in float v_shadow_blend;

out vec4 frag_color;

vec4 shade_creature() {
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_HUMANOID)
  if (v_material_id == 0 && v_color_role >= k_skeleton_bone_role &&
      v_color_role <= k_skeleton_ember_role) {
    vec3 surface = shade_skeleton(
        v_color_role, v_tex, v_pos_ws, normalize(v_normal_ws), v_eyelid_closure);
    return vec4(surface, 1.0);
  }
#endif
  if (v_material_id == k_dragon_material) {
    if (v_color_role == k_dragon_role_membrane &&
        dragon_wing_is_torn(v_pos_local, v_tex)) {
      discard;
    }
    vec3 dragon = shade_dragon(v_color_role,
                               v_tex,
                               v_pos_ws,
                               v_pos_local,
                               normalize(v_normal_ws),
                               v_color,
                               v_wear_params.x,
                               v_wear_params.y);
    return vec4(dragon, 1.0);
  }
  float seed = v_wear_params.w;
  int finish = v_color_role & k_role_finish_mask;
  bool blade_glow = finish == k_role_blade_glow_flag;
  int color_role = v_color_role & ~k_role_finish_mask;
  vec3 base = soi_coat_color(
      v_color, v_team_color, v_material_id, color_role, v_role_color_count, v_tex);
#if SOI_QUALITY_TIER == SOI_TIER_LOW
  float zoom = readable_zoom(v_pos_ws);
  if (zoom < 0.5) {
    base = apply_face_features(
        base, v_material_id, color_role, seed, v_tex, v_eyelid_closure, v_mouth_gap);
  }
  base = apply_cuts(base, v_material_id, color_role, v_pos_local, v_cuts);
  vec3 surface_normal = normalize(v_normal_ws);
  vec3 color = shade_low_character(
      base, surface_normal, v_pos_ws, v_material_id, color_role, blade_glow, zoom);
#else
  base = soi_vary_skin(base, v_material_id, color_role, seed);
  base = apply_hair_tone(base, v_material_id, color_role, v_tex);
  base = apply_cloak_trim(base, v_tex);
  base = apply_garment_detail(base, v_tex);
  base = apply_pelt_pattern(base, v_tex);
  base = apply_face_features(
      base, v_material_id, color_role, seed, v_tex, v_eyelid_closure, v_mouth_gap);
  float zoom = readable_zoom(v_pos_ws);

  int lighting_role = color_role;
  vec4 readable_wear = v_wear_params;
  readable_wear.x *= mix(1.0, k_readable_wear_far, zoom);
  readable_wear.y *= mix(1.0, k_readable_grime_far, zoom);
  readable_wear.z *= mix(1.0, k_readable_bare_far, zoom);
#if SOI_SURFACE_DETAIL
  base = apply_wear(base, v_material_id, color_role, v_pos_local, readable_wear);
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_HUMANOID)
  if (v_material_id == 0) {
    lighting_role = equipment_lighting_role(color_role, v_tex.x);
    base = honed_edge(base, v_tex);
  }
#endif
#endif
  base = apply_cuts(base, v_material_id, color_role, v_pos_local, v_cuts);

  vec3 mesh_normal = normalize(v_normal_ws);
  vec3 surface_normal = mesh_normal;
  // Resolve the finish once from the palette. Tarnish and wear may change
  // a plate's colour, but should never turn patches of it into cloth.
  float metal = character_metal_weight(
      v_material_id, lighting_role, v_color, finish == k_role_polished_metal_flag);
  vec3 normal_width = fwidth(mesh_normal);
  float variance = min(0.05, dot(normal_width, normal_width) / 12.0);
#if SOI_SURFACE_DETAIL
  float surface_height = 1.0;
  SoiPlace place = soi_place(v_pos_ws);
  SoiPlace modelled = soi_place(v_pos_local);
  float near = 1.0 - smoothstep(18.0, 26.0, distance(u_camera_position, v_pos_ws));
  if (near > 0.0) {
    SoiSurface surface = soi_character_surface(place,
                                               modelled,
                                               surface_normal,
                                               metal,
                                               v_material_id,
                                               lighting_role,
                                               v_role_color_count,
                                               v_tex.x);
    surface = soi_blend_surface(soi_plain_surface(surface_normal), surface, near);
    surface_normal = surface.normal;
    surface_height = surface.height;
    base *= surface.tone * soi_surface_cavity(surface, 0.30);
  }
#endif
  vec3 color =
      blade_glow
          ? soi_blade_steel(
                base, surface_normal, v_pos_ws, u_camera_position, zoom, variance)
          : shade_readable_character(base,
                                     surface_normal,
                                     v_pos_ws,
                                     v_material_id,
                                     lighting_role,
                                     zoom,
                                     metal,
                                     variance);
  // Told by a flat number, never by v_shadow: just outside a small triangle a blended
  // one can be anything, and one pixel that takes the long way holds up all beside it.
  float shadow = v_shadow;
  if (v_shadow_blend < 1.0) {
    shadow =
        mix(directional_shadow_amount(v_pos_ws, mesh_normal), v_shadow, v_shadow_blend);
  }
  if (is_wool(v_material_id, color_role, v_role_color_count)) {
    // Light soaks through wool, so one tuft hardly shades the next.
    shadow *= 0.45;
  }
  color *= mix(vec3(1.0), environment_shadow_tint(), shadow);

  vec3 local_light = local_lighting(v_pos_ws, surface_normal);
  local_light = local_light / (vec3(1.0) + local_light * 0.55);
  color += base * local_light * (blade_glow ? 0.16 : 1.0);
  if (blade_glow) {
    vec3 view_dir = normalize(u_camera_position - v_pos_ws);
    color += base * local_lighting_specular(v_pos_ws, surface_normal, view_dir, 1.0);
    color += soi_blade_glow(base, surface_normal, view_dir);
    return vec4(color, 1.0);
  }
  if (v_material_id == 0) {
    color *= mix(0.80, 1.0, smoothstep(0.0, 0.32, v_body_height));
  }
  color = soi_finish_character(color,
                               base,
                               surface_normal,
                               v_pos_ws,
                               u_camera_position,
                               v_material_id,
                               lighting_role,
                               zoom);
#if SOI_SURFACE_DETAIL
  // The broad reflection follows the curve of the plate, with a shallower
  // impression of the hammer marks than the diffuse light.
  vec3 finish_normal = normalize(mix(surface_normal, mesh_normal, 0.80 * metal));
  CharacterFinish detail = CharacterFinish(
      v_color, metal, surface_height, readable_wear.xy, variance, shadow);
  color = finish_close_surface(color,
                               base,
                               finish_normal,
                               v_pos_ws,
                               v_tex,
                               v_material_id,
                               lighting_role,
                               v_role_color_count,
                               v_eyelid_closure,
                               detail);
#endif
#endif
  if (v_material_id == 0 && v_role_color_count >= k_humanoid_role_cloth) {
    color = apply_team_accent(color,
                              v_team_color,
                              surface_normal,
                              v_pos_ws,
                              u_camera_position,
                              color_role,
                              v_team_emphasis);
  }
  return vec4(color, 1.0);
}

void main() {
  // A whole instance can leave early. Keep neighbouring fragments alive
  // for texture gradients until the screen-space fade is applied.
  if (v_alpha <= 0.0) {
    discard;
  }
  frag_color = shade_creature();
  if (character_fade_discards(v_alpha)) {
    discard;
  }
}
