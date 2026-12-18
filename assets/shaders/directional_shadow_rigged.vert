#version 330 core
#include "cloak_motion.glsl"
layout(location = 0) in vec3 a_position;
layout(location = 2) in vec2 a_tex;
layout(location = 3) in ivec4 a_bone_indices;
layout(location = 4) in vec4 a_bone_weights;
uniform mat4 u_light_vp;
uniform mat4 u_model;
uniform vec3 u_variation_scale;
uniform float u_character_motion;
layout(std140) uniform BonePalette {
  mat4 bones[64];
}
u_palette;
void main() {
  mat4 skin = a_bone_weights.x * u_palette.bones[a_bone_indices.x] +
              a_bone_weights.y * u_palette.bones[a_bone_indices.y] +
              a_bone_weights.z * u_palette.bones[a_bone_indices.z] +
              a_bone_weights.w * u_palette.bones[a_bone_indices.w];
  float weight_sum = dot(a_bone_weights, vec4(1.0));
  if (weight_sum < 0.001)
    skin = mat4(1.0);
  vec3 position = cloak_position(a_position, a_tex, u_model[3].xz, u_character_motion);
  gl_Position = u_light_vp * u_model * skin * vec4(position * u_variation_scale, 1.0);
}
