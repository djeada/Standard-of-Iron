#pragma once

#include <cstdint>

#include "game/systems/nation_id.h"

namespace Render::GL {

struct HorseVariant;

// Horses that share one anatomy still differ in their coats: bays of every tone, and
// dapple greys for Carthage.
void apply_nation_horse_coat(Game::Systems::NationID nation,
                             std::uint32_t seed,
                             HorseVariant& variant);

} // namespace Render::GL
