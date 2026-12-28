#pragma once

#include <QMatrix4x4>

#include <array>

#include "render/creature/iron_dragon/clips.h"

namespace Render::GL::IronDragon {

// Moves every bone from where it was modelled to where it is now.
struct Rig {
  std::array<QMatrix4x4, k_bones> bones;

  [[nodiscard]] auto operator[](Bone bone) const -> const QMatrix4x4& {
    return bones[static_cast<std::size_t>(bone)];
  }
};

[[nodiscard]] auto articulate(const Posture& pose, float sink, float aim_down) -> Rig;

} // namespace Render::GL::IronDragon
