#pragma once

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"

namespace Render::GL::Roman {

// The castra: a legion's camp. A stone-faced rampart under a palisade, a gate between
// two watchtowers, the headquarters at the end of its street and the men's tents beside
// it. World units; see roman_nation_buildings_layout.h.
auto build_castra_desc(BuildingState state) -> BuildingArchetypeDesc;

// The fabrica: the legion's armoury. Behind three arches two forges burn under their
// flues; the anvils, the quenching trough and the finished shields stand in its yard.
auto build_fabrica_desc(BuildingState state) -> BuildingArchetypeDesc;

} // namespace Render::GL::Roman
