#ifndef CREATURE_DATA_GLSL
#define CREATURE_DATA_GLSL

// Everything about the creatures of a frame lies in one buffer, which
// render/backend/creature_frame.cpp fills. Each creature takes eight texels:
//   0-2  rows of its world matrix
//   3    color and opacity
//   4    scale of the body, material
//   5    wear
//   6    role count + nock depth, texel of the first in u_poses, motion, eyelids
//   7    its pose, which lies in this buffer:  0, first texel in u_poses, and the
//                                              largest axis and move in it
//        or is ready-made:                     1, first bone, first bone of the pose it
//                                              turns into, how far it has got
uniform samplerBuffer u_creatures;
// The same buffer again, but in the 16-bit texels of a pose (packed_pose.h). The role
// colors are kept in them too.
uniform samplerBuffer u_poses;
// The frames of ready-made animation, which the loading screen uploads, and the
// largest axis and move in them.
uniform sampler2D u_baked_poses;
uniform vec2 u_baked_range;
uniform int u_last_bone;

const int k_bone_texels = 3;
const int k_baked_bones_per_row = 512;

// Matrices are kept as their first three rows. The fourth is always 0 0 0 1.
vec3 transform_point(mat3x4 rows, vec3 point) {
  return vec4(point, 1.0) * rows;
}

vec3 transform_direction(mat3x4 rows, vec3 direction) {
  return direction * mat3(rows);
}

vec3 matrix_origin(mat3x4 rows) {
  return vec3(rows[0].w, rows[1].w, rows[2].w);
}

// Kept as a share of the brightest one there can be.
vec3 creature_color(int texel) {
  const float k_brightest_color = 4.0;
  return texelFetch(u_poses, texel).rgb * k_brightest_color;
}

mat3x4 creature_world(int creature) {
  return mat3x4(texelFetch(u_creatures, creature),
                texelFetch(u_creatures, creature + 1),
                texelFetch(u_creatures, creature + 2));
}

mat3x4 baked_bone_shares(int bone) {
  ivec2 at =
      ivec2(bone % k_baked_bones_per_row * k_bone_texels, bone / k_baked_bones_per_row);
  return mat3x4(texelFetch(u_baked_poses, at, 0),
                texelFetch(u_baked_poses, at + ivec2(1, 0), 0),
                texelFetch(u_baked_poses, at + ivec2(2, 0), 0));
}

// The matrix of a bone as it is stored: every number as a share of the largest one,
// from 0 to 1.
mat3x4 bone_shares(vec4 pose, int bone) {
  bone = min(bone, u_last_bone);
  if (pose.x == 0.0) {
    int at = int(pose.y) + bone * k_bone_texels;
    return mat3x4(texelFetch(u_poses, at),
                  texelFetch(u_poses, at + 1),
                  texelFetch(u_poses, at + 2));
  }
  mat3x4 now = baked_bone_shares(int(pose.y) + bone);
  if (pose.w <= 0.0001) {
    return now;
  }
  mat3x4 next = baked_bone_shares(int(pose.z) + bone);
  return now + (next - now) * pose.w;
}

mat3x4 matrix_from_shares(mat3x4 shares, vec4 pose) {
  vec2 largest = pose.x == 0.0 ? pose.zw : u_baked_range;
  vec4 range = vec4(largest.xxx, largest.y);
  return mat3x4((shares[0] * 2.0 - 1.0) * range,
                (shares[1] * 2.0 - 1.0) * range,
                (shares[2] * 2.0 - 1.0) * range);
}

mat3x4 creature_bone(vec4 pose, int bone) {
  return matrix_from_shares(bone_shares(pose, bone), pose);
}

// `pull` is how much the first three bones pull at a corner, in shares of 255. The
// fourth one has what is left (render/geom/rigged_corner.h).
mat3x4 creature_skin(vec4 pose, uvec4 bones, uvec3 pull) {
  vec4 weights = vec4(pull, 255u - pull.x - pull.y - pull.z) / 255.0;
  mat3x4 shares = weights.x * bone_shares(pose, int(bones.x));
  if (weights.y != 0.0) {
    shares += weights.y * bone_shares(pose, int(bones.y));
  }
  if (weights.z != 0.0) {
    shares += weights.z * bone_shares(pose, int(bones.z));
  }
  if (weights.w != 0.0) {
    shares += weights.w * bone_shares(pose, int(bones.w));
  }
  return matrix_from_shares(shares, pose);
}

// Bow vertices carry the brace distance in U and signed limb height in V.
// The fractional role count is the nock depth in metres. The resting string
// is straight, and the loose arrow disappears into a degenerate triangle.
vec3 bow_position(vec3 position, vec2 uv, float roles) {
  if (uv.x > -20.0 || uv.x < -20.25) {
    return position;
  }
  float depth = fract(roles);
  if (depth == 0.0) {
    return uv.y > 2.5 ? vec3(0.0) : position;
  }

  float brace = -uv.x - 20.0;
  float draw = max(depth - brace, 0.0);
  if (uv.y > 1.5) {
    if (uv.y < 2.5) {
      // The centre ring follows the arrow past the inside of the grip.
      position.x -= 0.024;
    }
    position.z -= draw;
  } else {
    // The tips sweep back and in as the string takes up the load.
    float bend = uv.y * uv.y * draw;
    position.z -= 0.30 * bend;
    position.y -= sign(uv.y) * 0.41 * draw * bend;
  }
  return position;
}

#endif
