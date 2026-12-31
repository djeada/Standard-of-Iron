#version 330 core
#include "character_motion.glsl"
#include "character_roles.glsl"
#include "creature_data.glsl"
#include "directional_shadows.glsl"
#include "frame_data.glsl"
#include "quality.glsl"

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec2 a_tex;
layout(location = 3) in uvec4 a_bones;
// How much the first three bones pull, and the color role.
layout(location = 4) in uvec4 a_pull_and_role;
// The texel this creature starts at.
layout(location = 5) in uint a_creature;

uniform mat4 u_view_proj;

// Fade between fragment and vertex shadows over a band around the old
// detail boundary. Use the root distance for every vertex of a creature.
const float k_shadow_blend_start = 16.0;
const float k_shadow_blend_end = 20.0;

out vec3 v_normal_ws;
out vec2 v_tex;
out vec3 v_pos_ws;
out vec3 v_pos_local;
out float v_body_height;
flat out vec3 v_color;
flat out float v_alpha;
flat out int v_material_id;
flat out int v_color_role;
flat out int v_role_color_count;
flat out vec3 v_team_color;
flat out vec4 v_wear_params;
flat out vec4 v_cuts;
flat out float v_team_emphasis;
flat out float v_eyelid_closure;
flat out float v_mouth_gap;
out float v_shadow;
flat out float v_shadow_blend;

void main() {
  int creature = int(a_creature);
  mat3x4 world = creature_world(creature);
  vec4 tint = texelFetch(u_creatures, creature + 3);
  vec4 build = texelFetch(u_creatures, creature + 4);
  vec4 wear = texelFetch(u_creatures, creature + 5);
  vec4 traits = texelFetch(u_creatures, creature + 6);
  vec4 pose = texelFetch(u_creatures, creature + 7);

  vec3 normal = a_normal;
  vec3 position = character_position(
      a_position, a_tex, matrix_origin(world), traits.z, wear.w, normal);
  position = bow_position(position, a_tex, traits.x);
  mat3x4 skin = creature_skin(pose, a_bones, a_pull_and_role.xyz);
  vec3 body = transform_point(skin, position * build.xyz);
  vec3 place = transform_point(world, body);
  gl_Position = soi_stable_depth(u_view_proj * vec4(place, 1.0));

  v_normal_ws =
      normalize(transform_direction(world, transform_direction(skin, normal)));
  v_tex = a_tex;
  v_pos_ws = place;
  v_alpha = tint.a;
  v_material_id = int(build.w);
  // Surface patterns belong to the bind pose, including on moving equipment.
  // Only the darkening at ground level follows a lifted foot.
  v_pos_local = a_position;
  v_body_height = body.y;
  v_color_role = int(a_pull_and_role.w);
  v_role_color_count = int(traits.x);
  // A color belongs to a whole triangle. Looked up here, a crowd needs a fraction of
  // the lookups it would need per pixel.
  int first_color = int(traits.y);
  int role = v_color_role & ~k_role_finish_mask;
  bool has_role_color = role > 0 && role <= v_role_color_count;
  v_color = has_role_color ? creature_color(first_color, role - 1) : tint.rgb;
  v_team_color = v_role_color_count >= k_humanoid_role_cloth
                     ? creature_color(first_color, k_humanoid_role_cloth - 1)
                     : vec3(0.0);
  v_wear_params = wear;
  v_cuts = texelFetch(u_creatures, creature + 8);
  v_team_emphasis = float(int(traits.z) & 1);
  v_eyelid_closure = traits.w;
  v_mouth_gap = spoken_gap(traits.z);
#if SOI_QUALITY_TIER > SOI_TIER_LOW
  v_shadow_blend = smoothstep(k_shadow_blend_start,
                              k_shadow_blend_end,
                              distance(matrix_origin(world), u_camera_position));
  v_shadow = v_shadow_blend > 0.0
                 ? directional_shadow_amount(place, v_normal_ws, k_shadow_per_corner)
                 : 0.0;
#else
  v_shadow_blend = 1.0;
  v_shadow = 0.0;
#endif
}
