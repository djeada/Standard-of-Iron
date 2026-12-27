#pragma once

#include <QMatrix4x4>

#include "render/creature/iron_dragon/clips.h"

namespace Render::GL::IronDragon {
struct LimbFrames {
  QMatrix4x4 thigh, shank, foot;
};
struct WingFrames {
  QMatrix4x4 arm;
  std::array<QMatrix4x4, 4> sails;
};
struct Rig {
  QMatrix4x4 body, heart, head, jaw;
  std::array<QMatrix4x4, 3> neck;
  std::array<QMatrix4x4, k_tail_count> tail;
  std::array<LimbFrames, 4> legs;
  std::array<WingFrames, 2> wings;
};
[[nodiscard]] auto articulate(const Posture& pose, float sink, float aim_down) -> Rig;
} // namespace Render::GL::IronDragon
