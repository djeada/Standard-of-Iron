#pragma once

#include <QVector3D>

#include "animation/attack_pose_manifest.h"
#include "animation/pose_manifest.h"
#include "animation/rig/issue_weapons.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/runtime/pose_primitives.h"

namespace Render::GL {

struct SpearRenderConfig {
  QVector3D shaft_color{0.5F, 0.3F, 0.2F};
  QVector3D spearhead_color{0.70F, 0.71F, 0.76F};
  float spear_length = Animation::Rig::IssueWeapon::spear_shaft_length;
  float shaft_radius = 0.020F;
  float spearhead_length = Animation::Rig::IssueWeapon::spear_head_length;
  int material_id = 3;
};

inline auto spear_qvec_from_pose(const Animation::PoseVec3& value) -> QVector3D {
  return {value.x, value.y, value.z};
}

inline auto resolve_spear_direction(const AnimationInputs& inputs,
                                    float attack_phase = 0.0F) -> QVector3D {
  bool const authored = inputs.has_authored_action_clip && inputs.is_attacking;
  QVector3D spear_dir =
      spear_qvec_from_pose(Animation::resolve_humanoid_spear_direction({
          .hold_blend = hold_transition_amount(inputs),
          .is_mounted = inputs.is_mounted,
          .is_attacking = inputs.is_attacking,
          .is_melee = inputs.is_melee,
          .attack_phase = attack_phase,
          .authored_move = authored ? Animation::commander_spear_move_for_clip(
                                          inputs.authored_action_clip)
                                    : Animation::CommanderSpearMove::None,
          .authored_phase = inputs.authored_action_phase,
      }));
  if (spear_dir.lengthSquared() > 1.0e-6F) {
    spear_dir.normalize();
  } else {
    spear_dir = QVector3D(0.05F, 0.55F, 0.85F).normalized();
  }
  return spear_dir;
}

inline auto compute_offhand_spear_grip(const HumanoidPose& pose,
                                       const Animation::PoseVec3& spear_direction,
                                       const QVector3D& main_hand_pos,
                                       Side main_side,
                                       float along_offset,
                                       float y_drop = 0.05F,
                                       float lateral_offset = 0.05F) -> QVector3D {
  (void)y_drop;
  (void)lateral_offset;
  QVector3D spear_dir = spear_qvec_from_pose(spear_direction);
  if (spear_dir.lengthSquared() > 1.0e-6F) {
    spear_dir.normalize();
  } else {
    spear_dir = QVector3D(0.05F, 0.55F, 0.85F).normalized();
  }

  QVector3D const right_axis =
      Render::Humanoid::PosePrimitives::compute_right_axis(pose);
  QVector3D const palm_offset =
      ((main_side == Side::Left) ? right_axis : -right_axis) * 0.018F;
  QVector3D const shaft_origin = main_hand_pos + palm_offset;
  QVector3D const offhand_shoulder =
      (main_side == Side::Left) ? pose.shoulder_r : pose.shoulder_l;

  float const max_reach = Render::Humanoid::PosePrimitives::humanoid_arm_reach_limit(
      1.0F, Render::Humanoid::PosePrimitives::k_braced_arm_reach_fraction);
  float s = std::clamp(along_offset, -0.26F, 1.05F);
  QVector3D const rel = shaft_origin - offhand_shoulder;
  float const b = QVector3D::dotProduct(rel, spear_dir);
  float const c = QVector3D::dotProduct(rel, rel) - (max_reach * max_reach);
  float const disc = (b * b) - c;
  if (disc >= 0.0F) {
    float const root = std::sqrt(disc);
    float const s_min = std::max(-0.26F, -b - root);
    float const s_max = std::min(1.05F, -b + root);
    if (s_min <= s_max) {
      s = std::clamp(s, s_min, s_max);
    } else {
      s = std::clamp(-b, -0.26F, 1.05F);
    }
  } else {
    s = std::clamp(-b, -0.26F, 1.05F);
  }

  return shaft_origin + spear_dir * s;
}

} // namespace Render::GL
