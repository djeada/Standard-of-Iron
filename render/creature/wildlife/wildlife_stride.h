#pragma once

#include <array>

#include "render/creature/wildlife/wildlife_anatomy.h"

namespace Render::Wildlife {

// One way of moving, as data. Phases are fractions of a cycle.
struct Gait {
  float stride{0.0F};
  // Share of the cycle a foot spends on the ground.
  float stance{0.5F};
  float lift{0.0F};
  float reach{0.0F};
  float flex{0.0F};
  // When each foot lands, in rig leg order.
  std::array<float, k_leg_count> footfall{};

  // Rise over each planted foot; negative for gaits that bounce between them.
  float bob{0.0F};
  float sway{0.0F};
  float rock{0.0F};
  float arch{0.0F};
  float crouch{0.0F};
  float nod{0.0F};
  float tail{0.0F};
  float ears{0.0F};
};

// Ground covered in one cycle. The renderer turns distance travelled into phase with
// this, which is what keeps feet from sliding.
[[nodiscard]] constexpr auto gait_advance(const Gait& gait) noexcept -> float {
  return gait.stride / gait.stance;
}

[[nodiscard]] auto foot_at(const Gait& gait, float phase) noexcept -> Foot;

void add_stride(Posture& posture, const Gait& gait, float phase) noexcept;

} // namespace Render::Wildlife
