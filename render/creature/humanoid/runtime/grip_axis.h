#pragma once

#include <QQuaternion>
#include <QVector3D>

#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"

namespace Render::Humanoid {

// A spear is oblique to the wrist in bind space. Carry both axes through
// the same rotation, including the roll when a sweep crosses the body.
[[nodiscard]] inline auto
grip_for_weapon_direction(const QVector3D& wanted,
                          const QVector3D& baked,
                          bool right_hand = true) -> Render::GL::WeaponGrip {
  auto const bone = right_hand ? HumanoidBone::HandR : HumanoidBone::HandL;
  auto const& bind = humanoid_bind_palette()[static_cast<std::size_t>(bone)];
  auto const aim = QQuaternion::rotationTo(baked, wanted);
  return {.up = aim.rotatedVector(bind.column(1).toVector3D()),
          .right = aim.rotatedVector(bind.column(0).toVector3D())};
}

} // namespace Render::Humanoid
