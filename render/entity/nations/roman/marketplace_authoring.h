#pragma once

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"

namespace Render::GL::Roman {

auto build_marketplace_desc(BuildingState state) -> BuildingArchetypeDesc;

} // namespace Render::GL::Roman
