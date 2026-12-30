#pragma once

#include <QMatrix4x4>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Render::GL {

// How the shaders find a pose: the bones one after the other, each as the turn and the
// move that its matrix stands for. Bones are stiff, so there is nothing else in it. The
// first texel is the turn as a quaternion x y z w, from -1 to 1. The second is the move
// as shares of its longest part, from -1 to 1, and then that part as a share of
// k_longest_move, from 0 to 1. That puts a man's hand off by less than a tenth of a
// millimetre, and an army takes a third of the room it would as matrices of floats.
// assets/shaders/include/creature_data.glsl reads it.
using PoseTexel = std::array<std::uint16_t, 4>;

inline constexpr std::size_t k_max_pose_bones = 64;
inline constexpr std::size_t k_bone_texels = 2;
inline constexpr std::size_t k_bone_bytes = k_bone_texels * sizeof(PoseTexel);
// Further than a wing tip of the largest creature gets from where it was modelled.
inline constexpr float k_longest_move = 64.0F;
// Ready-made animation lies in a picture of this width, in bones.
inline constexpr std::size_t k_baked_bones_per_row = 512;

void pack_pose(std::span<const QMatrix4x4> bones, PoseTexel* out) noexcept;

// Room for one pose. Whoever works a pose out can leave it like this and spare the
// thread that draws the work.
struct PackedPose {
  std::array<PoseTexel, k_max_pose_bones * k_bone_texels> texels;

  void pack(std::span<const QMatrix4x4> bones) noexcept {
    pack_pose(bones, texels.data());
  }
};

} // namespace Render::GL
