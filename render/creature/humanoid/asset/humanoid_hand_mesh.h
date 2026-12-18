#pragma once

#include <span>

#include "render/creature/part_graph.h"

namespace Render::Humanoid {

// Fit only full-detail hands. The weapon sockets and the hand palette stay
// identical for both levels of detail.
void fit_humanoid_grips(std::span<Creature::PrimitiveInstance> parts, bool skeletal);

} // namespace Render::Humanoid
