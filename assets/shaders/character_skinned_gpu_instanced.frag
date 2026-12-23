#version 330 core
#include "character_shading.glsl"
#include "character_surfaces.glsl"
#include "directional_shadows.glsl"
#include "environment_lighting.glsl"
#include "local_lighting.glsl"
#include "noise.glsl"

in vec3 v_normal_ws;
in vec2 v_tex;
in vec3 v_pos_ws;
in vec3 v_pos_local;
flat in vec3 v_color;
flat in float v_alpha;
flat in int v_material_id;
flat in int v_color_role;
flat in int v_instance_id;
flat in int v_role_color_count;
flat in vec4 v_wear_params;
flat in float v_team_emphasis;
flat in float v_eyelid_closure;

uniform samplerBuffer u_role_color_tbo;
uniform int u_role_color_base;

out vec4 frag_color;

void main() {
  if (character_fade_discards(v_alpha)) {
    discard;
  }
#if SOI_CHARACTER_WANTS(SOI_CHARACTER_HUMANOID)
  if (v_material_id == 0 && v_color_role >= k_skeleton_bone_role &&
      v_color_role <= k_skeleton_ember_role) {
    vec3 surface = shade_skeleton(
        v_color_role, v_tex, v_pos_ws, normalize(v_normal_ws), v_eyelid_closure);
    frag_color = vec4(surface, 1.0);
    return;
  }
#endif
  int finish = v_color_role & k_role_finish_mask;
  bool blade_glow = finish == k_role_blade_glow_flag;
  int color_role = v_color_role & ~k_role_finish_mask;
  vec3 base = v_color;
  if (color_role > 0 && color_role <= v_role_color_count) {
    base = texelFetch(u_role_color_tbo,
                      u_role_color_base + v_instance_id * 32 + color_role - 1)
               .rgb;
  }
#if SOI_QUALITY_TIER == SOI_TIER_LOW
  float zoom = readable_zoom(v_pos_ws);
  if (zoom < 0.5) {
    base =
        apply_face_features(base, v_material_id, color_role, v_tex, v_eyelid_closure);
  }
  vec3 surface_normal = normalize(v_normal_ws);
  vec3 color = shade_low_character(base, surface_normal, v_pos_ws, blade_glow, zoom);
#else
  base = soi_vary_skin(base, v_material_id, color_role, v_wear_params.w);
  base = apply_hair_tone(base, v_material_id, color_role, v_tex);
  base = apply_cloak_trim(base, v_tex);
  base = apply_garment_detail(base, v_tex);
  base = apply_pelt_pattern(base, v_tex);
  base = apply_face_features(base, v_material_id, color_role, v_tex, v_eyelid_closure);
  float zoom = readable_zoom(v_pos_ws);

  vec4 readable_wear = v_wear_params;
  readable_wear.x *= mix(1.0, k_readable_wear_far, zoom);
  readable_wear.y *= mix(1.0, k_readable_grime_far, zoom);
  readable_wear.z *= mix(1.0, k_readable_blood_far, zoom);
#if SOI_SURFACE_DETAIL
  base = apply_wear(base, v_material_id, color_role, v_pos_local, readable_wear);
#endif

  vec3 surface_normal = normalize(v_normal_ws);
  vec3 color =
      blade_glow
          ? soi_blade_steel(base, surface_normal, v_pos_ws, u_camera_position, zoom)
          : shade_readable_character(
                base, surface_normal, v_pos_ws, v_material_id, color_role, zoom);
  color = apply_directional_shadow(color, v_pos_ws, surface_normal);

  vec3 local_light = local_lighting(v_pos_ws, surface_normal);
  local_light = local_light / (vec3(1.0) + local_light * 0.55);
  color += base * local_light * (blade_glow ? 0.16 : 1.0);
  if (blade_glow) {
    vec3 view_dir = normalize(u_camera_position - v_pos_ws);
    color += base * local_lighting_specular(v_pos_ws, surface_normal, view_dir, 1.0);
    color += soi_blade_glow(base, surface_normal, view_dir);
    frag_color = vec4(color, 1.0);
    return;
  }
  if (v_material_id == 0) {
    color *= mix(0.80, 1.0, smoothstep(0.0, 0.32, v_pos_local.y));
  }
  color = soi_finish_character(color,
                               base,
                               surface_normal,
                               v_pos_ws,
                               u_camera_position,
                               v_material_id,
                               color_role,
                               zoom);
#if SOI_SURFACE_DETAIL
  color = finish_close_surface(color,
                               base,
                               surface_normal,
                               v_pos_ws,
                               v_tex,
                               v_material_id,
                               color_role,
                               v_role_color_count,
                               v_eyelid_closure,
                               finish == k_role_polished_metal_flag);
#endif
#endif
  if (v_material_id == 0 && v_role_color_count >= k_humanoid_role_cloth) {
    vec3 team =
        texelFetch(u_role_color_tbo,
                   u_role_color_base + v_instance_id * 32 + k_humanoid_role_cloth - 1)
            .rgb;
    color = apply_team_accent(color,
                              team,
                              surface_normal,
                              v_pos_ws,
                              u_camera_position,
                              color_role,
                              v_team_emphasis);
  }
  frag_color = vec4(color, 1.0);
}
