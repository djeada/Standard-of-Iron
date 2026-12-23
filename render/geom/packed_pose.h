#pragma once

#include <QMatrix4x4>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Render::GL {

// How the shaders find a pose: the bones one after the other, each as the first three
// rows of its matrix. The fourth row is always 0 0 0 1 and is left out. Every number
// is kept in 16 bits, as a share of the largest one. That puts a man's hand off by less
// than a tenth of a millimetre, and an army takes half the room it would as floats.
// assets/shaders/include/creature_data.glsl reads it.
using PoseTexel = std::array<std::uint16_t, 4>;

inline constexpr std::size_t k_max_pose_bones = 64;
inline constexpr std::size_t k_bone_texels = 3;
inline constexpr std::size_t k_bone_bytes = k_bone_texels * sizeof(PoseTexel);
// Ready-made animation lies in a picture of this width, in bones.
inline constexpr std::size_t k_baked_bones_per_row = 512;

// The largest numbers in some poses. Moves have one of their own, because they are
// longer than the axes of a bone.
struct PoseRange {
  float axes{1.0F};
  float moves{1.0F};
};

[[nodiscard]] auto pose_range(std::span<const QMatrix4x4> bones) noexcept -> PoseRange;

void pack_pose(std::span<const QMatrix4x4> bones,
               const PoseRange& range,
               PoseTexel* out) noexcept;

// Room for one pose. Whoever works a pose out can leave it like this and spare the
// thread that draws the work.
struct PackedPose {
  PoseRange range;
  std::array<PoseTexel, k_max_pose_bones * k_bone_texels> texels;

  void pack(std::span<const QMatrix4x4> bones) noexcept {
    range = pose_range(bones);
    pack_pose(bones, range, texels.data());
  }
};

} // namespace Render::GL
