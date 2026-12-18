#ifndef RIGGED_GPU_SKIN_GLSL
#define RIGGED_GPU_SKIN_GLSL
#include "cloak_motion.glsl"

struct RiggedInstanceData {
  mat4 world;
  vec4 color_alpha;
  vec4 variation_material;
  vec4 wear_params;
  vec4 role_meta;
  uvec4 palette_ref;
  vec4 palette_blend;
};

layout(std430, binding = 0) readonly buffer RiggedVertexData {
  uint rg_vertex_words[];
};

layout(std430, binding = 2) readonly buffer RiggedOwnedPaletteData {
  mat4 rg_owned_palette[];
};

layout(std430, binding = 6) readonly buffer RiggedBakedPaletteData {
  mat4 rg_baked_palette[];
};

layout(std430, binding = 3) readonly buffer RiggedInstanceBuffer {
  RiggedInstanceData rg_instance[];
};

uniform mat4 u_view_proj;
uniform uint u_vertex_count;
uniform uint u_bone_count;
uniform uint u_instance_base;

const uint RG_WORDS_PER_VERTEX = 14u;

vec3 rg_position(uint v) {
  uint b = v * RG_WORDS_PER_VERTEX;
  return vec3(uintBitsToFloat(rg_vertex_words[b + 0u]),
              uintBitsToFloat(rg_vertex_words[b + 1u]),
              uintBitsToFloat(rg_vertex_words[b + 2u]));
}

vec3 rg_normal(uint v) {
  uint b = v * RG_WORDS_PER_VERTEX + 3u;
  return vec3(uintBitsToFloat(rg_vertex_words[b + 0u]),
              uintBitsToFloat(rg_vertex_words[b + 1u]),
              uintBitsToFloat(rg_vertex_words[b + 2u]));
}

vec2 rg_texcoord(uint v) {
  uint b = v * RG_WORDS_PER_VERTEX + 6u;
  return vec2(uintBitsToFloat(rg_vertex_words[b + 0u]),
              uintBitsToFloat(rg_vertex_words[b + 1u]));
}

uvec4 rg_bone_indices(uint v) {
  uint bone_bits = rg_vertex_words[v * RG_WORDS_PER_VERTEX + 8u];
  uvec4 indices = uvec4(bone_bits & 0xFFu,
                        (bone_bits >> 8u) & 0xFFu,
                        (bone_bits >> 16u) & 0xFFu,
                        (bone_bits >> 24u) & 0xFFu);
  return min(indices, uvec4(max(u_bone_count, 1u) - 1u));
}

vec4 rg_bone_weights(uint v) {
  uint b = v * RG_WORDS_PER_VERTEX + 9u;
  return vec4(uintBitsToFloat(rg_vertex_words[b + 0u]),
              uintBitsToFloat(rg_vertex_words[b + 1u]),
              uintBitsToFloat(rg_vertex_words[b + 2u]),
              uintBitsToFloat(rg_vertex_words[b + 3u]));
}

uint rg_color_role(uint v) {
  return rg_vertex_words[v * RG_WORDS_PER_VERTEX + 13u] & 0xFFu;
}

uint rg_primary_bone_index(uint v) {
  uint bone = rg_vertex_words[v * RG_WORDS_PER_VERTEX + 8u] & 0xFFu;
  return min(bone, max(u_bone_count, 1u) - 1u);
}

mat4 rg_bone_matrix(uint instance, uint bone) {
  uint stream_instance = u_instance_base + instance;
  uvec4 palette_ref = rg_instance[stream_instance].palette_ref;
  if (palette_ref.x == 0u) {
    return rg_owned_palette[palette_ref.y + bone];
  }
  mat4 first = rg_baked_palette[palette_ref.y + bone];
  float weight = rg_instance[stream_instance].palette_blend.x;
  if (weight <= 0.0001) {
    return first;
  }
  mat4 second = rg_baked_palette[palette_ref.z + bone];
  return first + (second - first) * weight;
}

mat4 rg_skin_matrix(uint v, uint instance) {
  uvec4 bi = rg_bone_indices(v);
  vec4 bw = rg_bone_weights(v);
  float wsum = bw.x + bw.y + bw.z + bw.w;
  if (wsum < 0.001) {
    return mat4(1.0);
  }

  if (bw.y == 0.0 && bw.z == 0.0 && bw.w == 0.0) {
    return bw.x == 1.0 ? rg_bone_matrix(instance, bi.x)
                       : bw.x * rg_bone_matrix(instance, bi.x);
  }

  mat4 skin = bw.x * rg_bone_matrix(instance, bi.x);
  if (bw.y != 0.0) {
    skin += bw.y * rg_bone_matrix(instance, bi.y);
  }
  if (bw.z != 0.0) {
    skin += bw.z * rg_bone_matrix(instance, bi.z);
  }
  if (bw.w != 0.0) {
    skin += bw.w * rg_bone_matrix(instance, bi.w);
  }
  return skin;
}

vec4 rg_clip_position(uint v, uint instance) {
  mat4 skin = rg_skin_matrix(v, instance);
  uint stream_instance = u_instance_base + instance;
  vec3 variation_scale = rg_instance[stream_instance].variation_material.xyz;
  vec3 position = cloak_position(rg_position(v),
                                 rg_texcoord(v),
                                 rg_instance[stream_instance].world[3].xz,
                                 rg_instance[stream_instance].role_meta.z);
  vec4 pos_local = vec4(position * variation_scale, 1.0);
  vec4 skinned_local = skin * pos_local;
  vec4 pos_world = rg_instance[stream_instance].world * skinned_local;
  return u_view_proj * pos_world;
}

vec4 rg_clip_position_rigid(uint v, uint instance) {
  mat4 skin = rg_bone_matrix(instance, rg_primary_bone_index(v));
  uint stream_instance = u_instance_base + instance;
  vec3 variation_scale = rg_instance[stream_instance].variation_material.xyz;
  vec3 position = cloak_position(rg_position(v),
                                 rg_texcoord(v),
                                 rg_instance[stream_instance].world[3].xz,
                                 rg_instance[stream_instance].role_meta.z);
  vec4 pos_local = vec4(position * variation_scale, 1.0);
  vec4 pos_world = rg_instance[stream_instance].world * (skin * pos_local);
  return u_view_proj * pos_world;
}

#endif
