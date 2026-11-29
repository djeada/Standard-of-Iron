#pragma once

#include "render/entity/registry.h"

namespace Render::GL {

// The mercenary camp: tents, fire and silver, the hirelings idling round the
// fire, two of them brawling for the onlookers, a slinger at his target, the
// paymaster bargaining, and Numidian horses on the picket line.
void register_mercenary_camp_renderers(EntityRendererRegistry& registry);

} // namespace Render::GL
