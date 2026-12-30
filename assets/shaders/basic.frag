#version 330 core
#include "basin_water.glsl"
#include "directional_shadows.glsl"
#include "environment_lighting.glsl"
#include "frame_data.glsl"
#include "lens_line.glsl"
#include "local_lighting.glsl"
#include "material_detail.glsl"

in vec3 v_normal;
in vec2 v_tex_coord;
in vec3 v_world_pos;

uniform sampler2D u_texture;
uniform bool u_use_texture;
uniform int u_material_id;
#ifdef SOI_PER_INSTANCE
// Opaque and translucent props carry their own colour and alpha in a batch.
flat in vec3 v_instance_color;
flat in float v_instance_alpha;
#define u_color v_instance_color
#define u_alpha v_instance_alpha
#else
uniform vec3 u_color;
uniform float u_alpha;
#endif

out vec4 frag_color;

float soi_resolve_ghost_alpha(float alpha) {
  if (alpha <= 1.0) {
    return alpha;
  }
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
  if ((bayer[cell.x + cell.y * 4] + 0.5) / 16.0 >= alpha - 1.0) {
    discard;
  }
  return 1.0;
}

void main() {
  if (soi_lens_hides(v_world_pos)) {
    discard;
  }
  vec3 color = u_color;
  if (u_use_texture) {
    color *= texture(u_texture, v_tex_coord).rgb;
  }

  vec3 normal = normalize(v_normal);
  int soi_material = u_material_id % 10;
  int painted_material = soi_material;
  if (soi_material == k_material_limewash) {
    soi_material = k_material_mineral;
  }
  int soi_damage_tier = u_material_id / 10;
  if (soi_material == k_material_water) {
    vec3 view_dir = normalize(u_camera_pos - v_world_pos);
    color = basin_water(v_world_pos, normal, view_dir, v_tex_coord, color).rgb;
    frag_color = vec4(color, soi_resolve_ghost_alpha(u_alpha));
    return;
  }
#if SOI_QUALITY_TIER == SOI_TIER_LOW
  color = soi_apply_damage_soot(color, v_world_pos, soi_damage_tier);
  color *= soi_surface_lighting(normal) + local_lighting(v_world_pos, normal);
#else
  vec3 surface_normal = normal;
  vec2 frame = painted_material == k_material_mineral ? v_tex_coord : vec2(0.0);
  SoiSurface surface = soi_material_surface(
      soi_place(v_world_pos), surface_normal, painted_material, frame);
  normal = surface.normal;
  color =
      soi_material_variation(color, v_world_pos, surface_normal, soi_material, frame);
  color *= surface.tone * soi_surface_cavity(surface, 0.45);
  color = soi_apply_damage_soot(color, v_world_pos, soi_damage_tier);

  float avg_color = (color.r + color.g + color.b) / 3.0;
  float wrap_amount = 0.04 + 0.12 * smoothstep(0.32, 0.48, avg_color) +
                      0.22 * smoothstep(0.55, 0.75, avg_color);
  if (soi_material == k_material_plant) {
    wrap_amount = 0.28;
  }
  vec3 albedo = color;
  color *= environment_lighting(normal, wrap_amount);
  color += soi_material_response(albedo, normal, v_world_pos, soi_material);
  color = apply_directional_shadow(color, v_world_pos, surface_normal);
  color += albedo * local_lighting(v_world_pos, normal);
#endif
  frag_color = vec4(color, soi_resolve_ghost_alpha(u_alpha));
}
