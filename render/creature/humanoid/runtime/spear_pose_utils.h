#pragma once

#include <QVector3D>

#include "animation/attack_pose_manifest.h"
#include "animation/pose_manifest.h"
#include "animation/rig/issue_weapons.h"
#include "render/creature/humanoid/humanoid_types.h"

namespace Render::GL {

struct SpearRenderConfig {
  QVector3D shaft_color{0.5F, 0.3F, 0.2F};
  QVector3D spearhead_color{0.70F, 0.71F, 0.76F};
  float spear_length = Animation::Rig::IssueWeapon::spear_shaft_length;
  float shaft_radius = 0.018F;
  float spearhead_length = Animation::Rig::IssueWeapon::spear_head_length;
  float spearhead_width = 0.070F;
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

} // namespace Render::GL
