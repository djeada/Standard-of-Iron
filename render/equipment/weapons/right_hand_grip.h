#pragma once

#include <QMatrix4x4>

#include "render/cache/static_attachment_spec.h"
#include "render/frame/render_archetype.h"

namespace Render::GL {

// The grip of the right hand in the bind pose: right, up, forward and its place.
[[nodiscard]] auto right_hand_grip() -> QMatrix4x4;

// Puts a thing into the grip of the right hand, where it stays for every pose.
[[nodiscard]] auto held_in_right_hand(const RenderArchetype& archetype,
                                      const QMatrix4x4& pose_in_grip)
    -> Render::Creature::StaticAttachmentSpec;

} // namespace Render::GL
