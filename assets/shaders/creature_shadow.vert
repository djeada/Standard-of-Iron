#version 330 core
#include "cloak_motion.glsl"
#include "creature_data.glsl"

layout(location = 0) in vec3 a_position;
layout(location = 2) in vec2 a_tex;
layout(location = 3) in uvec4 a_bones;
// How much the first three bones pull, and the color role.
layout(location = 4) in uvec4 a_pull_and_role;
// The texel this creature starts at.
layout(location = 5) in uint a_creature;

uniform mat4 u_light_vp;
uniform int u_one_bone;

void main() {
  int creature = int(a_creature);
  mat3x4 world = creature_world(creature);
  vec3 build = texelFetch(u_creatures, creature + 4).xyz;
  vec4 traits = texelFetch(u_creatures, creature + 6);
  vec4 pose = texelFetch(u_creatures, creature + 7);

  float motion = traits.z;
  vec3 position = cloak_position(a_position, a_tex, matrix_origin(world).xz, motion);
  position = bow_position(position, a_tex, traits.x);
  mat3x4 skin = u_one_bone != 0 ? creature_bone(pose, int(a_bones.x))
                                : creature_skin(pose, a_bones, a_pull_and_role.xyz);
  vec3 body = transform_point(skin, position * build);
  gl_Position = u_light_vp * vec4(transform_point(world, body), 1.0);
}
