#ifndef CREATURE_DATA_GLSL
#define CREATURE_DATA_GLSL

// Everything about the creatures of a frame lies in one buffer, which
// render/backend/creature_frame.cpp fills. Each creature takes nine texels:
//   0-2  rows of its world matrix
//   3    color and opacity
//   4    scale of the body, material
//   5    wear
//   6    role count + nock depth, texel of the first in u_colors, motion, eyelids
//   7    its pose, which came with the frame:  0, first texel in u_poses
//        or is ready-made:                     1, first bone, first bone of the pose it
//                                              turns into, how far it has got
//        or is the one it had last:            2, first texel in u_last_poses
//   8    where it has been cut (body_cuts.glsl)
uniform samplerBuffer u_creatures;
// The same buffer again, but in the 16-bit texels of a pose (packed_pose.h), and the
// one of the frame before.
uniform samplerBuffer u_poses;
uniform samplerBuffer u_last_poses;
// The role colors of everybody, which stay from frame to frame (kept_colors.h).
uniform samplerBuffer u_colors;
// The frames of ready-made animation, which the loading screen uploads.
uniform sampler2D u_baked_poses;
uniform int u_last_bone;

const int k_bone_texels = 2;
const int k_baked_bones_per_row = 512;
const float k_longest_move = 64.0;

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

// Kept as a share of the brightest one there can be. Colors that found no room in
// u_colors came with the frame, and are counted backwards from -1.
vec3 creature_color(int first, int index) {
  const float k_brightest_color = 4.0;
  vec4 shares = first >= 0 ? texelFetch(u_colors, first + index)
                           : texelFetch(u_poses, index - 1 - first);
  return shares.rgb * k_brightest_color;
}

mat3x4 creature_world(int creature) {
  return mat3x4(texelFetch(u_creatures, creature),
                texelFetch(u_creatures, creature + 1),
                texelFetch(u_creatures, creature + 2));
}

// A bone is stored as the turn and the move its matrix stands for.
mat3x4 bone_matrix(vec4 turn_shares, vec4 move_shares) {
  vec4 turn = turn_shares * 2.0 - 1.0;
  vec3 move = (move_shares.xyz * 2.0 - 1.0) * (move_shares.w * k_longest_move);
  vec3 twice = 2.0 * turn.xyz;
  vec3 squares = twice * turn.xyz;
  vec3 pairs = twice * turn.yzx;
  vec3 spins = twice * turn.w;
  return mat3x4(
      vec4(1.0 - squares.y - squares.z, pairs.x - spins.z, pairs.z + spins.y, move.x),
      vec4(pairs.x + spins.z, 1.0 - squares.x - squares.z, pairs.y - spins.x, move.y),
      vec4(pairs.z - spins.y, pairs.y + spins.x, 1.0 - squares.x - squares.y, move.z));
}

mat3x4 baked_bone(int bone) {
  ivec2 at =
      ivec2(bone % k_baked_bones_per_row * k_bone_texels, bone / k_baked_bones_per_row);
  return bone_matrix(texelFetch(u_baked_poses, at, 0),
                     texelFetch(u_baked_poses, at + ivec2(1, 0), 0));
}

mat3x4 creature_bone(vec4 pose, int bone) {
  bone = min(bone, u_last_bone);
  int at = int(pose.y) + bone * k_bone_texels;
  if (pose.x == 0.0) {
    return bone_matrix(texelFetch(u_poses, at), texelFetch(u_poses, at + 1));
  }
  if (pose.x == 2.0) {
    return bone_matrix(texelFetch(u_last_poses, at), texelFetch(u_last_poses, at + 1));
  }
  mat3x4 now = baked_bone(int(pose.y) + bone);
  if (pose.w <= 0.0001) {
    return now;
  }
  mat3x4 next = baked_bone(int(pose.z) + bone);
  return now + (next - now) * pose.w;
}

// `pull` is how much the first three bones pull at a corner, in shares of 255. The
// fourth one has what is left (render/geom/rigged_corner.h).
mat3x4 creature_skin(vec4 pose, uvec4 bones, uvec3 pull) {
  vec4 weights = vec4(pull, 255u - pull.x - pull.y - pull.z) / 255.0;
  mat3x4 skin = weights.x * creature_bone(pose, int(bones.x));
  if (weights.y != 0.0) {
    skin += weights.y * creature_bone(pose, int(bones.y));
  }
  if (weights.z != 0.0) {
    skin += weights.z * creature_bone(pose, int(bones.z));
  }
  if (weights.w != 0.0) {
    skin += weights.w * creature_bone(pose, int(bones.w));
  }
  return skin;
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
