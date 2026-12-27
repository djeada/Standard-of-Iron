#pragma once

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"

namespace Render::GL::Carthage {

[[nodiscard]] auto build_home_desc(BuildingState state,
                                   int variant = 0) -> BuildingArchetypeDesc;

} // namespace Render::GL::Carthage
