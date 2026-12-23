#pragma once

#include <cstdint>
#include <span>

#include "render/cache/static_attachment_spec.h"
#include "render/creature/part_graph.h"

namespace Render::Creature {
struct BakedRiggedMeshCpu;
struct CreatureSpec;
} // namespace Render::Creature

namespace Render::Humanoid {

// Fit only full-detail hands. The weapon sockets and the hand palette stay
// identical for both levels of detail.
void fit_humanoid_grips(std::span<Creature::PrimitiveInstance> parts, bool skeletal);

// A loadout can occupy either hand independently. Only the resulting pose
// participates in body sharing, so a change of helmet doesn't copy the body.
struct HandPose {
  Creature::AttachmentGrip left{Creature::AttachmentGrip::Upright};
  Creature::AttachmentGrip right{Creature::AttachmentGrip::Upright};

  [[nodiscard]] auto cache_key() const noexcept -> std::uint8_t {
    return static_cast<std::uint8_t>(static_cast<unsigned int>(left) |
                                     (static_cast<unsigned int>(right) << 4U));
  }
};

auto hand_pose_for_loadout(const Creature::CreatureSpec& spec,
                           Creature::CreatureLOD lod,
                           std::span<const Creature::StaticAttachmentSpec> attachments)
    -> HandPose;

void apply_hand_pose(Creature::BakedRiggedMeshCpu& body,
                     const Creature::CreatureSpec& spec,
                     std::span<const QMatrix4x4> bind,
                     HandPose pose);

} // namespace Render::Humanoid
