#pragma once

#include "systems/formation_combat_geometry.h"
#include "systems/hill_footing.h"

namespace Engine::Core {
class TransformComponent;
}

namespace Game::Systems {

class Pathfinding;

// How a company's block stands on a hilltop: closed up by `scale`, and slid by
// (shift_x, shift_z) metres in the world away from the edge.
struct HilltopFit {
  float scale{1.0F};
  float shift_x{0.0F};
  float shift_z{0.0F};

  [[nodiscard]] auto operator==(const HilltopFit&) const -> bool = default;
};

// The scale at which the closest two men of the layout are shoulder to shoulder.
[[nodiscard]] auto
tightest_hilltop_scale(const FormationCombat::FormationLayout& layout) -> float;

struct HilltopBlock {
  const Engine::Core::TransformComponent& transform;
  const Pathfinding& pathfinder;
  const HillFooting& footing;
  const FormationCombat::FormationLayout& layout;
  float frame_sign{1.0F};
};

[[nodiscard]] auto stands_whole(const HilltopBlock& block,
                                const HilltopFit& fit) -> bool;

// The least disturbance that puts the whole block on the hilltop, no tighter
// than `tightest`. Where it cannot all fit, the one that puts the most men on.
[[nodiscard]] auto search_hilltop_fit(const HilltopBlock& block,
                                      float tightest) -> HilltopFit;

} // namespace Game::Systems
