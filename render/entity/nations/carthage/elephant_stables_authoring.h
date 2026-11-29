#pragma once

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"

namespace Render::GL::Carthage {

// The Punic elephant stables: a three-stall hall under an Egyptian gorge
// cornice, a fenced paddock with a trough, a howdah mounting ramp and fodder.
// Authored in world units (spawned at scale 1); see elephant_stables_layout.h.
auto build_elephant_stables_desc(BuildingState state) -> BuildingArchetypeDesc;

} // namespace Render::GL::Carthage
