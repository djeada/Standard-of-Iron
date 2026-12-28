#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <array>
#include <cstddef>
#include <cstdint>

#include "render/creature/skeleton.h"

namespace Render::Wildlife {

enum class Bone : std::uint8_t {
  Root = 0,
  Body = 1,
  Chest = 2,
  ShoulderFL = 3,
  KneeFL = 4,
  FootFL = 5,
  ShoulderFR = 6,
  KneeFR = 7,
  FootFR = 8,
  ShoulderBL = 9,
  KneeBL = 10,
  FootBL = 11,
  ShoulderBR = 12,
  KneeBR = 13,
  FootBR = 14,
  NeckTop = 15,
  Head = 16,
  Jaw = 17,
  EarL = 18,
  EarR = 19,
  TailBase = 20,
  TailTip = 21,
  Count = 22,
};

inline constexpr std::size_t k_bone_count = static_cast<std::size_t>(Bone::Count);
inline constexpr std::size_t k_leg_count = 4U;

inline constexpr int k_wildlife_material_id = 7;

using BonePalette = std::array<QMatrix4x4, k_bone_count>;

[[nodiscard]] constexpr auto
bone_index(Bone bone) noexcept -> Render::Creature::BoneIndex {
  return static_cast<Render::Creature::BoneIndex>(bone);
}

struct LegJoints {
  QVector3D shoulder{};
  QVector3D knee{};
  QVector3D foot{};
  QVector3D toe{};
  // The axis the knee bends about, and which way the paw calls right.
  QVector3D hinge{1.0F, 0.0F, 0.0F};
  QVector3D paw_right{1.0F, 0.0F, 0.0F};
};

struct RigPose {
  QVector3D root{};

  QVector3D body_rear{};
  QVector3D body_front{};

  // How far the back bows up from the straight line between hips and chest.
  float spine_arch{0.0F};

  // Which way each half of the animal calls right. An animal on its side has rolled
  // these; without them its bones lie down but its body stays upright. Its legs have
  // their own.
  QVector3D body_right{1.0F, 0.0F, 0.0F};
  QVector3D head_right{1.0F, 0.0F, 0.0F};

  std::array<LegJoints, k_leg_count> legs{};

  QVector3D withers{};
  QVector3D poll{};
  QVector3D muzzle{};
  QVector3D jaw_hinge{};
  QVector3D jaw_tip{};

  QVector3D ear_base_l{};
  QVector3D ear_tip_l{};
  QVector3D ear_base_r{};
  QVector3D ear_tip_r{};

  QVector3D tail_base{};
  QVector3D tail_mid{};
  QVector3D tail_tip{};
};

[[nodiscard]] auto
wildlife_topology() noexcept -> const Render::Creature::SkeletonTopology&;

void evaluate_wildlife_skeleton(const RigPose& pose, BonePalette& out) noexcept;

[[nodiscard]] auto spine_middle(const RigPose& pose) noexcept -> QVector3D;

} // namespace Render::Wildlife
