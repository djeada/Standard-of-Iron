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

// Degrees, and metres for `lift` and `advance`. All zero is the skeleton at rest.
struct WingPose {
  float stroke{};                              // up
  float sweep{};                               // forward
  float twist{};                               // leading edge down
  float elbow{};                               // folded
  float wrist{};                               // folded
  std::array<float, k_finger_count> fingers{}; // tips bent up
};
struct LegPose {
  float spread{}; // away from the body
  float hip{};    // back
  float knee{};
  float ankle{};
  float toes{};
};
struct Posture {
  float lift{}, advance{};
  float pitch{}, roll{}, yaw{}; // of the body, nose down
  float arch{};                 // hips against the chest
  std::array<float, k_neck_count> neck{};
  float swivel{}, nod{}, tilt{}; // of the gaze, whatever the body does
  float jaw{};
  float heat{}, flare{}, lock{};
  std::array<WingPose, 2> wings{};
  std::array<LegPose, 4> legs{};
  std::array<float, k_tail_count> sway{}, curl{};
};

[[nodiscard]] auto sample(const Flight& flight) -> Posture;

} // namespace Render::GL::IronDragon
