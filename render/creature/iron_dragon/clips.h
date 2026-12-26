#pragma once

#include <array>

#include "render/creature/iron_dragon/anatomy.h"

namespace Render::GL::IronDragon {
struct Flight {
  float time{};
  float speed{};
  float turn{};
  float attack{};
  float flinch{};
  float recoil_side{};
  float death{};
  bool alert{};
  bool wounded{};
};
struct WingPose {
  float stroke{};
  std::array<float, 4> fold{};
};
struct Posture {
  float lift{}, advance{}, pitch{}, roll{};
  float neck{}, swivel{}, nod{}, tilt{}, jaw{};
  float flare{}, heat{}, lock{}, breathe{};
  std::array<WingPose, 2> wings{};
  std::array<float, 4> tuck{}, grip{};
  std::array<float, k_tail_count> sway{}, curl{};
};
[[nodiscard]] auto sample(const Flight& flight) -> Posture;
} // namespace Render::GL::IronDragon
