#pragma once

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"
#include "render/entity/town_dress.h"

namespace Render::GL {

// A walled plot with rows of corn, its store and what the harvest leaves lying about.
// Both nations farm alike; they only build and thresh in their own way.
[[nodiscard]] auto build_farm_desc(const Dress::Style& style,
                                   BuildingState state,
                                   int stage) -> BuildingArchetypeDesc;

} // namespace Render::GL
