#pragma once

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"

namespace Render::GL::Carthage {

// The mercenary camp: a paymaster's pavilion with the silver on the table, a
// Gallic hide tent, a Numidian mapalia, an Iberian cone tent, a camp fire, a
// horse line, a roped brawling ring and a slinger's mark. World units (scale 1);
// see mercenary_camp_layout.h.
auto build_mercenary_camp_desc(BuildingState state) -> BuildingArchetypeDesc;

} // namespace Render::GL::Carthage
