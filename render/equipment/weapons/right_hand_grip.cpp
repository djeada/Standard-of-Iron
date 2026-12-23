#include "render/equipment/weapons/right_hand_grip.h"

#include <QVector4D>

#include <cstddef>
#include <cstdint>

#include "render/creature/humanoid/asset/bind_skeleton.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/equipment/attachment_builder.h"

namespace Render::GL {

auto right_hand_grip() -> QMatrix4x4 {
  auto const& grip = Render::Humanoid::humanoid_bind_body_frames().grip_r;
  QMatrix4x4 frame;
  frame.setColumn(0, QVector4D(grip.right, 0.0F));
  frame.setColumn(1, QVector4D(grip.up, 0.0F));
  frame.setColumn(2, QVector4D(grip.forward, 0.0F));
  frame.setColumn(3, QVector4D(grip.origin, 1.0F));
  return frame;
}

auto held_in_right_hand(const RenderArchetype& archetype,
                        const QMatrix4x4& pose_in_grip)
    -> Render::Creature::StaticAttachmentSpec {
  constexpr auto k_bone =
      static_cast<std::size_t>(Render::Humanoid::HumanoidBone::HandR);
  return Render::Equipment::build_socket_static_attachment({
      .archetype = &archetype,
      .socket_bone_index = static_cast<std::uint16_t>(k_bone),
      .bind_bone_transform = Render::Humanoid::humanoid_bind_palette()[k_bone],
      .bind_socket_transform = right_hand_grip(),
      .mesh_from_socket = pose_in_grip,
  });
}

} // namespace Render::GL
