#include "render/equipment/slung_equipment.h"

#include <QMatrix4x4>
#include <QVector3D>

#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"

namespace Render::GL {
namespace {

using Render::Humanoid::HumanoidBone;

// Attachments are authored around the bind pose, where a blade points ahead
// of the fist and a shield faces ahead of the arm. Both turn about the grip.

// Over the right shoulder, the blade falling towards the left hip.
auto slung_weapon() -> QMatrix4x4 {
  auto const& frames = Render::Humanoid::humanoid_bind_body_frames();
  QMatrix4x4 move;
  move.translate(frames.back.origin + QVector3D(0.15F, 0.16F, -0.10F));
  move.rotate(-26.0F, 0.0F, 0.0F, 1.0F);
  move.rotate(90.0F, 1.0F, 0.0F, 0.0F);
  move.translate(-frames.grip_r.origin);
  return move;
}

// Flat against the back with its face to whoever follows him.
auto slung_shield() -> QMatrix4x4 {
  auto const& frames = Render::Humanoid::humanoid_bind_body_frames();
  QMatrix4x4 move;
  move.translate(frames.back.origin + QVector3D(0.0F, -0.12F, -0.12F));
  move.rotate(180.0F, 0.0F, 1.0F, 0.0F);
  move.translate(-frames.grip_l.origin);
  return move;
}

} // namespace

auto sling_hand_equipment(std::string_view debug_name,
                          Render::Creature::ArchetypeId armed)
    -> Render::Creature::ArchetypeId {
  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const* source = registry.get(armed);
  if (source == nullptr) {
    return armed;
  }
  auto slung = *source;
  slung.debug_name = debug_name;
  for (std::size_t i = 0; i < slung.bake_attachment_count; ++i) {
    auto& held = slung.bake_attachments[i];
    auto const bone = static_cast<HumanoidBone>(held.socket_bone_index);
    if (bone != HumanoidBone::HandR && bone != HumanoidBone::HandL) {
      continue;
    }
    held.local_offset =
        (bone == HumanoidBone::HandR ? slung_weapon() : slung_shield()) *
        held.local_offset;
    held.socket_bone_index = static_cast<std::uint16_t>(HumanoidBone::Chest);
  }
  auto const id = registry.register_archetype(slung);
  return id != Render::Creature::k_invalid_archetype ? id : armed;
}

} // namespace Render::GL
