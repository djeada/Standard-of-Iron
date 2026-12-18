#version 330 core
#include "character_motion.glsl"

// OpenGL 3.3 has instanced draws and texture buffers even without SSBOs.
// The batch begins with the role colors consumed by the shared fragment
// shader. Each instance then has eight header texels and three rows per bone.
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec2 a_tex;
layout(location = 3) in ivec4 a_bone_indices;
layout(location = 4) in vec4 a_bone_weights;
layout(location = 5) in uint a_color_role;

uniform samplerBuffer u_role_color_tbo;
uniform int u_instance_base;
uniform int u_bone_count;
uniform mat4 u_view_proj;

out vec3 v_normal_ws;
out vec2 v_tex;
out vec3 v_pos_ws;
out vec3 v_pos_local;
flat out vec3 v_color;
flat out float v_alpha;
flat out int v_material_id;
flat out int v_color_role;
flat out int v_instance_id;
flat out int v_role_color_count;
flat out vec4 v_wear_params;
flat out float v_team_emphasis;
flat out float v_eyelid_closure;

mat4 load_bone(int first, int index) {
  int at = first + 8 + 3 * min(index, u_bone_count - 1);
  return transpose(mat4(texelFetch(u_role_color_tbo, at),
                        texelFetch(u_role_color_tbo, at + 1),
                        texelFetch(u_role_color_tbo, at + 2),
                        vec4(0.0, 0.0, 0.0, 1.0)));
}

void main() {
  int first = u_instance_base + gl_InstanceID * (8 + 3 * u_bone_count);
  mat4 world = mat4(texelFetch(u_role_color_tbo, first),
                    texelFetch(u_role_color_tbo, first + 1),
                    texelFetch(u_role_color_tbo, first + 2),
                    texelFetch(u_role_color_tbo, first + 3));
  vec4 tint = texelFetch(u_role_color_tbo, first + 4);
  vec4 variation = texelFetch(u_role_color_tbo, first + 5);
  vec4 roles = texelFetch(u_role_color_tbo, first + 7);
  mat4 skin = a_bone_weights.x * load_bone(first, a_bone_indices.x);
  if (a_bone_weights.y != 0.0)
    skin += a_bone_weights.y * load_bone(first, a_bone_indices.y);
  if (a_bone_weights.z != 0.0)
    skin += a_bone_weights.z * load_bone(first, a_bone_indices.z);
  if (a_bone_weights.w != 0.0)
    skin += a_bone_weights.w * load_bone(first, a_bone_indices.w);
  if (dot(a_bone_weights, vec4(1.0)) < 0.001)
    skin = mat4(1.0);

  vec3 normal = a_normal;
  v_wear_params = texelFetch(u_role_color_tbo, first + 6);
  vec3 position = character_position(
      a_position, a_tex, world[3].xyz, roles.z, v_wear_params.w, normal);
  vec4 local = skin * vec4(position * variation.xyz, 1.0);
  vec4 pos = world * local;
  gl_Position = u_view_proj * pos;
  v_normal_ws = normalize(mat3(world) * mat3(skin) * normal);
  v_tex = a_tex;
  v_pos_ws = pos.xyz;
  v_pos_local = local.xyz;
  v_color = tint.rgb;
  v_alpha = tint.a;
  v_material_id = int(variation.w);
  v_color_role = int(a_color_role);
  v_instance_id = gl_InstanceID;
  v_role_color_count = int(roles.x);
  v_team_emphasis = float(int(roles.z) & 1);
  v_eyelid_closure = roles.w;
}
